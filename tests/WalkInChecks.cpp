// Walking about inside the RVs, the coaches and the double-decker (vehicles/WalkIn.h): for every vehicle with a
// walk-in plan (assets/walk-in/), on the showroom's flat floor: F at its door opens it; walked in from outside he
// ends up on its floor (up its steps); stood anywhere on that floor he stays on it (nothing falls through); driven
// off by someone else and turned, he's carried along and stays inside, on the floor; at a seat and at the bed F sits
// him down or lays him down and F gets him up again inside; a locker opens; he takes the wheel and gets up from it;
// back out through the door he stands on the ground outside. REDLINE_CAR="name": only those whose name holds it.
#include <chrono>
#include <thread>
#include "CarModels.h"
#include "Cars.h"
#include "Simulation.h"
#include "Streets.h"
#include "Traffic.h"
#include "World.h"
#include "showroom/VehicleShowroom.h"
#include "vehicles/WalkIn.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

using namespace sandbox;

namespace {

int failures = 0;
void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++failures;
}

glm::vec3 toWorld(const Car& c, const glm::vec3& l) { return c.current.position + c.current.rotation * l; }
glm::vec3 toLocal(const Car& c, const glm::vec3& w) { return glm::inverse(c.current.rotation) * (w - c.current.position); }

void run(Simulation& sim, const SimInput& in, int steps)
{
    for (int i = 0; i < steps; ++i)
        sim.update(in, Simulation::kStep);
}

void press(Simulation& sim)
{
    SimInput f;
    f.enterExit = true;
    sim.update(f, Simulation::kStep);
    run(sim, SimInput{}, 2);
}

// Walk toward a point (world), up to `seconds`; stops within 0.25 m of it.
void walkTo(Simulation& sim, const Car& car, const glm::vec3& local, float seconds)
{
    for (int i = 0; i < int(seconds * 60.0f); ++i) {
        const glm::vec3 to = toWorld(car, local), me = sim.player().feet();
        const glm::vec2 d(to.x - me.x, to.z - me.z);
        if (glm::length(d) < 0.25f)
            break;
        SimInput w;
        w.move = {0.0f, 1.0f};
        w.cameraYaw = std::atan2(d.x, -d.y);
        sim.update(w, Simulation::kStep);
        if (std::getenv("REDLINE_WALK_DEBUG") && i % 20 == 0) {
            const glm::vec3 l = toLocal(car, me);
            std::printf("      walking: local %.2f %.2f %.2f   ahead:", double(l.x), double(l.y), double(l.z));
            const glm::vec3 dir = glm::normalize(glm::vec3(d.x, 0.0f, d.y));
            const glm::vec3 side(-dir.z, 0.0f, dir.x);
            for (float w : {-0.3f, 0.0f, 0.3f})
                for (float h : {0.05f, 0.2f, 0.4f, 0.8f, 1.2f, 1.7f})
                    std::printf(" %.2f", double(sim.walkIn().cabinRay(car.id, me + side * w + glm::vec3(0.0f, h, 0.0f), me + side * w + glm::vec3(0.0f, h, 0.0f) + dir * 1.0f)));
            std::printf("\n");
        }
    }
    run(sim, SimInput{}, 20);
}

} // namespace

int main()
{
    const char* only = std::getenv("REDLINE_CAR");
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation sim(world);
    showroom::VehicleShowroom room;
    room.open(sim); // (its flat floor, off the map; nothing stands on it until it's filled)
    sim.spawnPlayer(room.entrance(), room.entranceYaw());
    run(sim, SimInput{}, 30);
    const glm::vec3 floorAt = room.entrance() + glm::vec3(0.0f, 0.0f, 25.0f);
    int tested = 0;
    const auto& cat = carCatalogue();
    for (size_t m = 0; m < cat.size(); ++m) {
        const CarModelData& md = sim.carModels()[m];
        const std::string name = cat[m].make + " " + cat[m].model;
        if (!md.walk || cat[m].slug == "reserved" || (only && name.find(only) == std::string::npos))
            continue;
        const WalkInPlan& plan = *md.walk;
        ++tested;
        std::printf("%s\n", name.c_str());
        sim.cars().clear();
        // (A caravan stands hitched behind its pickup, as it's met in the game: the pickup tows it off below.)
        const int tower = md.physics.trailer ? towPartner(int(m)) : -1;
        Car* carp = nullptr;
        uint32_t towerId = 0;
        if (tower >= 0) {
            const CarModelData& tm = sim.carModels()[size_t(tower)];
            const glm::vec3 behind(0.0f, 0.0f, towPoint(tm, md).z - md.coupling.z);
            if (Car* t = sim.spawnRig(tower, int(m), 0, floorAt - behind, 0.0f)) {
                towerId = t->id;
                carp = sim.cars().coupledTo(*t);
            }
        } else {
            carp = sim.spawnCar(int(m), 0, floorAt, 0.0f);
        }
        if (!carp) {
            check(false, name + ": spawned", 0);
            continue;
        }
        const uint32_t id = carp->id;
        auto car = [&]() -> Car& { return *sim.cars().byId(id); };
        // Whoever drives it off: itself, or the pickup towing it.
        auto driver = [&]() -> Car& { return *sim.cars().byId(towerId ? towerId : id); };
        if (std::getenv("REDLINE_WALK_DEBUG") && towerId)
            std::printf("    rig: pickup at %.2f %.2f %.2f, caravan at %.2f %.2f %.2f\n", double(driver().current.position.x), double(driver().current.position.y),
                        double(driver().current.position.z), double(car().current.position.x), double(car().current.position.y), double(car().current.position.z));
        sim.spawnPlayer(toWorld(car(), plan.outside + glm::vec3(0.0f, 0.05f, 0.0f)), 0.0f);
        // (The cabin's shape is built on a worker in real time while these steps run far faster than that.)
        for (int i = 0; i < (plan.low ? 10 : 6 * 60) && !sim.walkIn().hasCabin(id); ++i) {
            run(sim, SimInput{}, 1);
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
            if (std::getenv("REDLINE_WALK_DEBUG") && i % 60 == 0)
                std::printf("    %d s: light body %zu triangles, pack version %d\n", i / 60, sim.carModels()[m].body.indices.size() / 3, sim.carModels()[m].packVersion);
        }
        check(plan.low != sim.walkIn().hasCabin(id), name + (plan.low ? ": too low to stand in, so no cabin" : ": its cabin is made once he's near"), 0);
        if (plan.low) {
            press(sim);
            check(sim.walkInSpot() >= 0, name + ": low inside: F at the door puts him on a seat", sim.walkInSpot());
            if (plan.spots.size() >= 8) {
                const int was = sim.walkInSpot();
                for (float side : {1.0f, -1.0f}) {
                    SimInput shove;
                    shove.move = {side, 0.0f};
                    run(sim, shove, 2);
                    run(sim, SimInput{}, 30);
                }
                check(sim.walkInSpot() >= 0, name + ": left/right shifts him from seat to seat", float(sim.walkInSpot() - was));
            }
            press(sim);
            const glm::vec3 l = toLocal(car(), sim.player().feet());
            check(sim.player().state() == Player::State::OnFoot, name + ": and F gets him out again", 0);
            (void)l;
            continue;
        }
        // Hitched, F at its coupler unhitches it; a folding camper, F at its front then sets it up for camp (its
        // door stays shut until it's up).
        if (towerId) {
            const glm::vec3 byCoupler(md.coupling.x + 0.9f, 0.05f, md.coupling.z - 0.3f);
            sim.spawnPlayer(toWorld(car(), byCoupler), 0.0f, false);
            run(sim, SimInput{}, 30);
            const std::string prompt = sim.walkInPrompt();
            if (std::getenv("REDLINE_WALK_DEBUG")) {
                const glm::vec3 q = toLocal(car(), sim.player().feet());
                std::printf("    by the coupler: local %.2f %.2f %.2f (coupler %.2f %.2f %.2f), prompt '%s'\n", double(q.x), double(q.y), double(q.z),
                            double(md.coupling.x), double(md.coupling.y), double(md.coupling.z), prompt.c_str());
            }
            press(sim);
            run(sim, SimInput{}, 30);
            check(prompt == "F: unhitch it" && !(car().hitch && car().hitch->coupled()), name + ": F at its coupler unhitches it", 0);
            if (plan.camp) {
                press(sim);
                run(sim, SimInput{}, 4 * 60);
                const float up = sim.walkInPrompt() == "F: pack it down for the road" ? 1.0f : 0.0f;
                float work = 0.0f;
                for (size_t k = 0; k < md.workNames.size(); ++k)
                    if (md.workNames[k] == "camp")
                        work = car().work[k];
                check(work > 0.99f && up > 0.5f, name + ": F at its front sets it up for camp", work);
            }
            sim.spawnPlayer(toWorld(car(), plan.outside + glm::vec3(0.0f, 0.05f, 0.0f)), 0.0f, false);
            run(sim, SimInput{}, 30);
        }
        // Its door up its side (a land fortress's stern): F at the foot of its ladder climbs it, onto the step by the door.
        auto ride = [&]() {
            for (int i = 0; i < 20 * 60 && sim.player().state() != Player::State::OnFoot; ++i)
                sim.update(SimInput{}, Simulation::kStep);
            run(sim, SimInput{}, 30);
            return toLocal(car(), sim.player().feet());
        };
        if (plan.ladder.size() >= 2) {
            press(sim);
            const glm::vec3 up = ride();
            check(plan.contains(up, 0.0f) && up.y > plan.ladder.back().y - 0.2f && sim.player().state() == Player::State::OnFoot,
                  name + ": F at the foot of its ladder, up it onto the step by its door", up.y);
            // (Along the step to just short of the door, facing it.)
            const glm::vec3 mid = (plan.doorLo + plan.doorHi) * 0.5f;
            glm::vec3 to(mid.x - up.x, 0.0f, mid.z - up.z);
            const float far = glm::length(to);
            walkTo(sim, car(), up + to / std::max(far, 0.01f) * std::max(0.0f, far - 0.55f), 3.0f);
            run(sim, SimInput{}, 20);
            const glm::vec3 at = toLocal(car(), sim.player().feet());
            std::printf("    on the step: %.2f %.2f %.2f (door middle %.2f %.2f %.2f), prompt '%s'\n", double(at.x), double(at.y), double(at.z),
                        double(mid.x), double(mid.y), double(mid.z), sim.walkInPrompt().c_str());
        }
        // F at the door opens it (an open platform has none: he walks straight on).
        if (!plan.opening) {
            press(sim);
            run(sim, SimInput{}, 90);
            const float open = car().door[size_t(plan.door & 3)];
            check(open > 0.85f, name + ": F at its door opens it", open);
        }
        // In through the doorway and up its steps, onto the floor.
        const glm::vec3 doorMid = (plan.doorLo + plan.doorHi) * 0.5f;
        const bool side = std::abs(doorMid.x) > (plan.hi.x - plan.lo.x) * 0.3f;
        const glm::vec3 in = side ? glm::vec3(doorMid.x * 0.2f, 0.0f, doorMid.z) : glm::vec3(doorMid.x, 0.0f, plan.doorHi.z + 1.2f);
        if (plan.duck)
            press(sim); // (too low to walk through upright: F ducks him in)
        else
            walkTo(sim, car(), in, 6.0f);
        run(sim, SimInput{}, 20);
        glm::vec3 l = toLocal(car(), sim.player().feet());
        if (std::getenv("REDLINE_WALK_DEBUG"))
            std::printf("    in at local %.2f %.2f %.2f (aimed at %.2f %.2f)\n", double(l.x), double(l.y), double(l.z), double(in.x), double(in.z));
        check(plan.contains(l, 0.0f) && l.y > std::min(plan.floor, plan.doorLo.y + 0.05f) - 0.3f,
              name + (plan.opening ? ": walked on from the street, up onto its platform" : ": walked in from outside, up onto its floor"), l.y);
        // Up its stairs to the deck above, and back down.
        // (F at their foot: he climbs them, a tight spiral, and steps off at the top; F there brings him down.)
        if (!plan.stairs.empty()) {
            auto climb = [&]() {
                press(sim);
                for (int i = 0; i < 20 * 60 && sim.player().state() != Player::State::OnFoot; ++i)
                    sim.update(SimInput{}, Simulation::kStep);
                run(sim, SimInput{}, 30);
                return toLocal(car(), sim.player().feet());
            };
            // (To their foot from the side it faces: round the flight, not under it, when that's in the way.)
            {
                const glm::vec3 foot = plan.stairs.front(), top = plan.stairs.back();
                glm::vec3 away(foot.x - top.x, 0.0f, foot.z - top.z);
                away = glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec3(0.0f, 0.0f, 1.0f);
                const glm::vec3 perp(-away.z, 0.0f, away.x), approach = foot + away * 0.9f;
                const glm::vec3 mid((foot.x + top.x) * 0.5f, foot.y, (foot.z + top.z) * 0.5f);
                auto clear = [&](const glm::vec3& a, const glm::vec3& b) {
                    for (float h : {0.3f, 1.0f, 1.7f})
                        if (sim.walkIn().cabinRay(car().id, toWorld(car(), glm::vec3(a.x, foot.y + h, a.z)), toWorld(car(), glm::vec3(b.x, foot.y + h, b.z))) < 1.0f)
                            return false;
                    return true;
                };
                const glm::vec3 me = toLocal(car(), sim.player().feet());
                // (Behind them, past their top, he goes round beside them.)
                if (glm::dot(glm::vec3(me.x - foot.x, 0.0f, me.z - foot.z), away) < 0.0f) {
                    glm::vec3 w = mid + perp * 1.45f;
                    if (!clear(me, w) || !clear(w, approach))
                        w = mid - perp * 1.45f;
                    walkTo(sim, car(), top - away * 0.9f + (w - mid), 6.0f);
                    walkTo(sim, car(), w, 6.0f);
                }
                walkTo(sim, car(), approach, 5.0f);
            }
            walkTo(sim, car(), plan.stairs.front(), 5.0f);
            const glm::vec3 up = climb();
            const float top = plan.decks.empty() ? plan.stairs.back().y : plan.decks.front();
            check(up.y > top - 0.2f && sim.player().state() == Player::State::OnFoot, name + ": F at its stairs, up them onto the deck above", up.y);
            walkTo(sim, car(), plan.stairs.back() + glm::vec3(0.0f, 0.0f, 0.6f), 3.0f);
            walkTo(sim, car(), plan.stairs.back(), 3.0f);
            const glm::vec3 down = climb();
            check(down.y < plan.stairs.front().y + 0.3f && plan.contains(down, 0.0f), name + ": ... and F at the top brings him back down", down.y);
        }
        // Under a roof lower than he is tall, he stoops.
        if (plan.headroom > 0.0f && plan.headroom < sim.player().rig().height() + 0.04f) {
            sim.spawnPlayer(toWorld(car(), glm::vec3(0.0f, plan.floor + 0.05f, (plan.lo.z + plan.hi.z) * 0.5f)), 0.0f, false);
            run(sim, SimInput{}, 40);
            check(sim.player().stooping(), name + ": its roof is lower than he is tall, so he stoops", plan.headroom);
        }
        // Stood anywhere on its floor, he stays on it: the middle of each 1 m of its length.
        int fell = 0;
        float worst = 0.0f;
        std::vector<float> dropFrom{std::max(plan.lo.y + 0.4f, plan.hi.y - 1.95f)}; // (feet; his head just under its roof)
        if (!plan.decks.empty()) {
            dropFrom = {plan.floor + 0.3f}; // (each deck: just over its floor)
            for (float d : plan.decks)
                dropFrom.push_back(d + 0.3f);
        }
        for (float z = plan.lo.z + 0.8f; z < plan.hi.z - 0.8f; z += 1.0f)
        for (float y : dropFrom) {
            const glm::vec3 at(0.0f, y, z);
            sim.spawnPlayer(toWorld(car(), at), 0.0f, false);
            run(sim, SimInput{}, 50);
            const glm::vec3 q = toLocal(car(), sim.player().feet());
            if (!plan.contains(q, 0.0f) || q.y < std::min(plan.lo.y + 0.2f, plan.doorLo.y - 0.1f)) {
                ++fell;
                if (std::getenv("REDLINE_WALK_DEBUG"))
                    std::printf("    fell from z %.2f: now local %.2f %.2f %.2f\n", double(z), double(q.x), double(q.y), double(q.z));
            }
            worst = std::max(worst, plan.lo.y + 0.2f - q.y);
        }
        check(fell == 0, name + (plan.decks.empty() ? ": dropped onto its floor every metre along it, he stays on it (none fall through)"
                                                    : ": dropped onto each deck every metre along it, he stays in it (none fall through)"), fell);
        // A seat and the bed: F sits him down (or lays him down), F gets him up again, inside.
        for (size_t s = 0; s < plan.spots.size(); ++s) {
            const WalkInPlan::Spot& sp = plan.spots[s];
            // From the aisle beside it (a seat facing along the vehicle), or in front of it (one facing across),
            // turned toward it.
            glm::vec3 near = sp.at - glm::vec3(0.0f, sp.kind == WalkInPlan::Spot::Kind::Bed ? 0.6f : 0.45f, 0.0f);
            // (A seat further out than a reach from the middle, in a cab with no aisle (a fortress's radio
            // operator's): from just inboard of it.)
            if (sp.kind == WalkInPlan::Spot::Kind::Sit && std::abs(std::sin(sp.yaw)) < 0.5f)
                near.x = std::abs(near.x) < 1.1f ? std::clamp(near.x, -0.1f, 0.1f) : near.x - std::copysign(0.6f, near.x);
            else
                near += glm::vec3(std::sin(sp.yaw), 0.0f, std::cos(sp.yaw)) * 0.5f;
            const glm::vec3 look = car().current.rotation * (sp.at - near);
            sim.spawnPlayer(toWorld(car(), near + glm::vec3(0.0f, 0.3f, 0.0f)), std::atan2(look.x, look.z), false);
            run(sim, SimInput{}, 40);
            press(sim);
            // (Sat down on the seat beside it, nearer the aisle: shift over.)
            for (float side : {1.0f, -1.0f, -1.0f})
                if (sim.walkInSpot() >= 0 && sim.walkInSpot() != int(s)) {
                    SimInput shove;
                    shove.move = {side, 0.0f};
                    run(sim, shove, 2);
                    run(sim, SimInput{}, 30);
                }
            const bool sat = sim.walkInSpot() == int(s);
            run(sim, SimInput{}, 30);
            press(sim);
            if (std::getenv("REDLINE_WALK_DEBUG")) {
                const glm::vec3 a = toLocal(car(), sim.player().feet());
                std::printf("    %s: sat %d, stood at local %.2f %.2f %.2f state %d\n", sp.name.c_str(), int(sat), double(a.x), double(a.y), double(a.z), int(sim.player().state()));
                for (int k = 0; k < 4; ++k) {
                    run(sim, SimInput{}, 10);
                    const glm::vec3 b = toLocal(car(), sim.player().feet());
                    std::printf("      then %.2f %.2f %.2f\n", double(b.x), double(b.y), double(b.z));
                }
            }
            run(sim, SimInput{}, 40);
            const glm::vec3 q = toLocal(car(), sim.player().feet());
            check(sat && sim.player().state() == Player::State::OnFoot && plan.contains(q, 0.0f),
                  name + ": " + sp.name + ": F " + (sp.kind == WalkInPlan::Spot::Kind::Bed ? "lays him down" : "sits him down") +
                      ", F gets him up inside",
                  q.y);
        }
        // A locker (the first that's handed over) opens.
        for (size_t u = 0; u < plan.uses.size(); ++u)
            if (!plan.uses[u].door && plan.uses[u].part >= 0) {
                car().useTarget[u] = 1.0f;
                run(sim, SimInput{}, 60);
                check(car().use[u] > 0.95f, name + ": " + plan.uses[u].piece + " opens", car().use[u]);
                car().useTarget[u] = 0.0f;
                break;
            }
        // The wheel: F takes it, F gets up from it into the cabin (not a pickup's camper: its cab is apart).
        if (!plan.noWheel) {
        sim.spawnPlayer(toWorld(car(), plan.wheel + glm::vec3(0.0f, 0.3f, 0.0f)), 0.0f, false);
        run(sim, SimInput{}, 40);
        if (std::getenv("REDLINE_WALK_DEBUG")) {
            const glm::vec3 q = toLocal(car(), sim.player().feet());
            std::printf("    at the wheel spot: local %.2f %.2f %.2f, prompt '%s'\n", double(q.x), double(q.y), double(q.z), sim.walkInPrompt().c_str());
        }
        press(sim);
        const bool atWheel = sim.playerCar() == &car();
        press(sim);
        run(sim, SimInput{}, 40);
        l = toLocal(car(), sim.player().feet());
        check(atWheel && !sim.playerCar() && plan.contains(l, 0.0f), name + ": F at the driver's seat takes the wheel, F gets him up inside", l.y);
        }
        // Back out: to the door, F if it's shut, through it, onto the ground.
        // (Stood just inside the door on its floor, facing it: finding the way there round the furniture is the
        // player's; the way through the doorway is what's checked.)
        const glm::vec3 inDoor = side ? glm::vec3(doorMid.x - (doorMid.x > 0.0f ? 0.5f : -0.5f), plan.floor + 0.1f, doorMid.z)
                                      : glm::vec3(doorMid.x, plan.floor + 0.1f, plan.doorHi.z + 0.5f);
        const glm::vec3 faceDoor = car().current.rotation * (doorMid - inDoor);
        sim.spawnPlayer(toWorld(car(), inDoor), std::atan2(faceDoor.x, faceDoor.z), false);
        run(sim, SimInput{}, 30);
        if (std::getenv("REDLINE_WALK_DEBUG"))
            std::printf("    at the door inside: door %.2f target %.2f, prompt '%s'\n", double(car().door[size_t(plan.door & 3)]),
                        double(car().doorTarget[size_t(plan.door & 3)]), sim.walkInPrompt().c_str());
        if (!plan.opening && car().doorTarget[size_t(plan.door & 3)] < 0.5f)
            press(sim);
        run(sim, SimInput{}, 60);
        if (std::getenv("REDLINE_WALK_DEBUG")) {
            const glm::vec3 q = toLocal(car(), sim.player().feet());
            std::printf("    after F: door %.2f target %.2f, state %d car %p, at %.2f %.2f %.2f\n", double(car().door[size_t(plan.door & 3)]),
                        double(car().doorTarget[size_t(plan.door & 3)]), int(sim.player().state()), (void*)sim.playerCar(), double(q.x), double(q.y), double(q.z));
        }
        if (plan.duck) {
            press(sim); // (F ducks him out)
            run(sim, SimInput{}, 30);
        }
        if (plan.ladder.size() >= 2) {
            // Out onto the step, F at the top of the ladder: down it, onto the ground.
            walkTo(sim, car(), plan.ladder.back(), 4.0f);
            press(sim);
            ride();
        }
        walkTo(sim, car(), plan.outside + (plan.outside - in) * 0.5f, 7.0f);
        l = toLocal(car(), sim.player().feet());
        const float ground = floorAt.y;
        check(!plan.contains(l, 0.0f) && std::abs(sim.player().feet().y - ground) < 0.5f,
              name + ": back out through the door, standing on the ground outside", sim.player().feet().y - ground);
        // (Last, as it ends up elsewhere on the hall's floor, maybe beside a car on show.)
        // Someone else drives it off and turns; he stands in the middle and is carried along.
        // (In the middle of its length, but a step away from the door's well.)
        const float midZ = (plan.lo.z + plan.hi.z) * 0.5f;
        // (Kept inside its box: a carrier's troop bay is only a couple of metres long.)
        const float awayZ = std::clamp(std::abs(doorMid.z - midZ) < 1.2f ? midZ + (doorMid.z > midZ ? -1.2f : 1.2f) : midZ,
                                       plan.lo.z + 0.35f, plan.hi.z - 0.35f);
        const glm::vec3 standAt(0.0f, plan.decks.empty() ? std::max(plan.lo.y + 0.4f, plan.hi.y - 1.95f) : plan.floor + 0.05f, awayZ);
        sim.spawnPlayer(toWorld(car(), standAt), 0.0f, false);
        run(sim, SimInput{}, 60);
        const glm::vec3 before = toLocal(car(), sim.player().feet());
        if (towerId && !(car().hitch && car().hitch->coupled()))
            sim.cars().couple(driver(), car()); // (hitched again where it stands, for the drive)
        driver().aiDriving = true;
        float strayed = 0.0f, lowest = 9.0f, top = 0.0f;
        bool out = false;
        for (int i = 0; i < 10 * 60; ++i) {
            driver().aiInput = {};
            driver().aiInput.throttle = i < 6 * 60 ? 0.45f : 0.0f;
            driver().aiInput.brake = i < 6 * 60 ? 0.0f : 0.6f;
            driver().aiInput.steer = i > 2 * 60 && i < 5 * 60 ? 0.35f : 0.0f;
            sim.update(SimInput{}, Simulation::kStep);
            const glm::vec3 q = toLocal(car(), sim.player().feet());
            if (std::getenv("REDLINE_WALK_DEBUG") && (i < 40 ? i % 3 == 0 : i % 30 == 0))
                std::printf("      riding: local %.2f %.2f %.2f, speed %.2f tower %.2f gap %.2f, inside %u state %d\n", double(q.x), double(q.y), double(q.z),
                            double(car().vehicle->state().forwardSpeed), double(driver().vehicle->state().forwardSpeed), double(glm::length(driver().current.position - car().current.position)), sim.walkIn().inside(), int(sim.player().state()));
            strayed = std::max(strayed, glm::length(glm::vec2(q.x - before.x, q.z - before.z)));
            lowest = std::min(lowest, q.y);
            top = std::max(top, std::abs(car().vehicle->state().forwardSpeed));
            out = out || !plan.contains(q, 0.0f);
        }
        driver().aiDriving = false;
        run(sim, SimInput{}, 60);
        check(!out && lowest > before.y - 0.15f, name + ": driven off and turned (top " + std::to_string(int(top * 3.6f)) +
                                                     " km/h), he's carried along on its floor", lowest - before.y);
        check(strayed < 1.5f, name + ": ... and barely slides about while it brakes and turns", strayed);
    }
    check(tested > 0, "vehicles with a walk-in plan tested", tested);

    // Y at the wheel on a city street: a driver takes over and drives on round town like traffic while he stands
    // in the back; Y again, the driver pulls over; F at the wheel, it's his again.
    for (size_t m = 0; m < cat.size(); ++m) {
        if (cat[m].slug != "ostrander-meridienne-45" || (only && (cat[m].make + " " + cat[m].model).find(only) == std::string::npos))
            continue;
        const WalkInPlan& plan = *sim.carModels()[m].walk;
        const std::string name = cat[m].make + " " + cat[m].model + " on the street";
        std::printf("%s\n", name.c_str());
        sim.cars().clear();
        room.close(sim);
        // A long straight street near the middle of town, in its lane.
        glm::vec3 at(0.0f);
        float yaw = 0.0f;
        bool found = false;
        // (Round the street the car shows stand on, downtown.)
        const glm::vec2 rel = glm::vec2(964.0f, -538.0f) - world->origin() - glm::vec2(world->roadWidth() * 0.5f);
        const int gx = int(std::round(rel.x / world->pitch())), gz = int(std::round(rel.y / world->pitch()));
        for (int r = 0; r < 6 && !found; ++r)
            for (int lz = gz - r; lz <= gz + r && !found; ++lz)
                for (int lx = gx - r; lx <= gx + r && !found; ++lx)
                    for (const Heading h : {Heading::PosZ, Heading::PosX, Heading::NegZ, Heading::NegX}) {
                        int nx = lx, nz = lz;
                        step(nx, nz, h);
                        if (streets::roadFrom(*world, lx, lz, h) != RoadKind::Street || streets::roadFrom(*world, nx, nz, h) != RoadKind::Street)
                            continue;
                        const glm::vec2 d = headingDir(h), c = streets::junctionCentre(*world, lx, lz) + d * 22.0f + rightOf(d) * streets::laneOffset(*world);
                        at = {c.x, streets::roadHeight(*world, c) + 0.3f, c.y};
                        yaw = std::atan2(d.x, d.y);
                        found = true;
                        break;
                    }
        check(found, name + ": a street to try it on", 0);
        if (!found)
            break;
        sim.spawnPlayerInCar(int(m), at, yaw);
        run(sim, SimInput{}, 120);
        Car* carp = const_cast<Car*>(sim.playerCar());
        check(carp != nullptr, name + ": at its wheel", 0);
        if (!carp)
            break;
        const uint32_t id = carp->id;
        auto car = [&]() -> Car& { return *sim.cars().byId(id); };
        SimInput y;
        y.askPilot = true;
        sim.update(y, Simulation::kStep);
        for (int i = 0; i < 6 * 60 && !sim.walkIn().hasCabin(id); ++i) {
            run(sim, SimInput{}, 1);
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        check(!sim.playerCar() && sim.walkInDriverHas(car()), name + ": Y, a driver takes the wheel and he gets up", 0);
        const glm::vec3 start = car().current.position;
        float lowest = 9.0f;
        bool out = false;
        for (int i = 0; i < 20 * 60; ++i) {
            sim.update(SimInput{}, Simulation::kStep);
            const glm::vec3 q = toLocal(car(), sim.player().feet());
            lowest = std::min(lowest, q.y - plan.floor);
            out = out || !plan.contains(q, 0.0f);
        }
        const float went = glm::length(glm::vec2(car().current.position.x - start.x, car().current.position.z - start.z));
        check(went > 30.0f, name + ": ... and drives it on down the street", went);
        check(!out && lowest > -0.3f, name + ": ... while he stands inside, on its floor", lowest);
        sim.update(y, Simulation::kStep);
        run(sim, SimInput{}, 10 * 60);
        const float speed = std::abs(car().vehicle->state().forwardSpeed);
        check(speed < 0.5f, name + ": Y again, the driver pulls over", speed);
        sim.spawnPlayer(toWorld(car(), plan.wheel + glm::vec3(0.0f, 0.0f, -0.55f)), 0.0f, false);
        run(sim, SimInput{}, 30);
        press(sim);
        check(sim.playerCar() == &car() && !car().traffic && !sim.walkInDriverHas(car()), name + ": F at the wheel, it's his again", 0);
    }
    std::printf(failures ? "FAILED: %d check(s) failed\n" : "PASSED: 0 check(s) failed\n", failures);
    return failures ? 1 : 0;
}
