// Headless wildlife and hunting checks on the real island (no window):
// the game's own simulation, out in the wild country.
//
//   * animals spawn around the player where they'd live (on land, out of
//     towns), several species of them;
//   * a herd notices a person running at it and flees;
//   * a rifle shot to the chest kills a deer (a ragdoll), and the hunting
//     code counts it;
//   * holding E over the carcass skins it into a pelt;
//   * at Bass Ackwards' counter the pelt sells for cash, and a licence and a
//     bow can be bought;
//   * walking into Old Ironjaw's country brings out the legendary bear.
//
// Run RedlineWildlifeChecks; it prints what happened and returns non-zero
// if any check failed.

#include "Simulation.h"
#include "World.h"
#include "wild/WildCountry.h"

#include <redline/Log.h>

#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <memory>
#include <set>
#include <string>

using namespace sandbox;
using wildlife::AnimalState;
using wildlife::SpeciesId;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

void run(Simulation& sim, const SimInput& in, float seconds)
{
    const int steps = int(seconds * 60.0f);
    for (int i = 0; i < steps; ++i)
        sim.update(in, Simulation::kStep);
}

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    sim.trafficEnabled = false;
    sim.pedestriansEnabled = false;
    const wild::WildCountry& wc = wild::wildCountry(*world);
    const wild::Poi* meadow = wc.find(wild::PoiKind::ElkMeadow);
    const wild::Poi* store = wc.find(wild::PoiKind::OutdoorStore);
    const wild::Poi* den = wc.find(wild::PoiKind::BearDen);
    for (const wild::Poi& p : wc.pois())
        if (p.kind != wild::PoiKind::HuntingStand)
            std::printf("    %s at %.0f, %.0f\n", p.name.c_str(), double(p.position.x), double(p.position.y));
    check(meadow && store && den, "wild country has its store, meadow and bear den", double(wc.pois().size()));
    if (!meadow || !store || !den)
        return 1;

    std::printf("Spawning around the elk meadow:\n");
    sim.dropPlayerAt(meadow->position.x, meadow->position.y, 0.0f);
    SimInput idle;
    run(sim, idle, 12.0f);
    std::set<int> kinds;
    int onLand = 0, total = 0;
    for (const auto& a : sim.wildlife().animals()) {
        ++total;
        kinds.insert(int(a->species));
        const glm::vec2 p = flat(a->position);
        if (world->island().heightAt(p) > 0.5f && !world->island().inlandWater(p))
            ++onLand;
    }
    check(total >= 10, "animals spawned around the player", total);
    check(kinds.size() >= 3, "several species", double(kinds.size()));
    check(onLand == total, "every animal on dry land", onLand);

    // A herd of deer 30 m ahead: sprint at them and they run.
    std::printf("A herd that sees you coming:\n");
    sim.wildlife().autoSpawn = false;
    for (const auto& a : sim.wildlife().animals())
        (void)a;
    sim.wildlife().clear();
    run(sim, idle, 0.5f);
    const glm::vec3 feet = sim.player().feet();
    const float yaw = sim.player().yaw();
    const glm::vec2 fwd(std::sin(yaw), std::cos(yaw));
    sim.wildlife().spawnGroup(*world, SpeciesId::Whitetail, flat(feet) + fwd * 30.0f, 4);
    run(sim, idle, 1.0f);
    SimInput sprint;
    sprint.move = {0.0f, 1.0f};
    sprint.sprint = true;
    sprint.cameraYaw = std::atan2(fwd.x, -fwd.y); // (the camera looks the way the player runs)
    bool fled = false;
    for (int i = 0; i < 6 * 60 && !fled; ++i) {
        sim.update(sprint, Simulation::kStep);
        for (const auto& a : sim.wildlife().animals())
            fled = fled || a->state == AnimalState::Flee;
    }
    check(fled, "the deer ran", fled ? 1.0 : 0.0);

    // A rifle shot to a deer standing still.
    std::printf("A shot, a kill, a pelt:\n");
    sim.wildlife().clear();
    run(sim, idle, 0.5f);
    const glm::vec3 me = sim.player().feet();
    // The flattest line of sight 25 m out (the meadow sits on a hillside).
    glm::vec2 at = flat(me) + glm::vec2(0.0f, -25.0f);
    float shotYaw = 0.0f, bestRise = 1e9f;
    for (int k = 0; k < 16; ++k) {
        const float a = float(k) * 0.3927f;
        const glm::vec2 p = flat(me) + glm::vec2(std::sin(a), -std::cos(a)) * 25.0f;
        float worst = 0.0f;
        for (int j = 1; j <= 5; ++j) {
            const glm::vec2 q = glm::mix(flat(me), p, float(j) / 5.0f);
            worst = std::max(worst, std::abs(world->island().heightAt(q) - me.y));
        }
        if (worst < bestRise) {
            bestRise = worst;
            at = p;
            shotYaw = a;
        }
    }
    const uint32_t deerId = sim.wildlife().spawn(*world, SpeciesId::Whitetail, at, shotYaw + 1.5708f, true);
    if (wildlife::Animal* deer = sim.wildlife().find(deerId))
        deer->posing = true; // stands broadside for the shot
    sim.combat().give(combat::WeaponId::HuntingRifle, 20);
    sim.combat().select(combat::WeaponId::HuntingRifle);
    run(sim, idle, 1.5f);
    SimInput aim;
    aim.combat.aim = true;
    aim.cameraYaw = shotYaw; // looking toward the deer
    bool killed = false;
    for (int i = 0; i < 4 * 60 && !killed; ++i) {
        const wildlife::Animal* deer = sim.wildlife().find(deerId);
        if (!deer)
            break;
        const glm::vec3 eye = sim.player().focus() + glm::vec3(0.0f, 0.1f, 0.0f);
        aim.combat.cameraPos = eye;
        aim.combat.cameraDir = glm::normalize(deer->bones[wildlife::Chest].position - eye);
        aim.combat.fire = aim.combat.firePressed = i == 90;
        sim.update(aim, Simulation::kStep);
        sim.combat().takeShots();
        killed = deer->state == AnimalState::Dead;
    }
    run(sim, idle, 1.0f);
    const wildlife::Animal* deer = sim.wildlife().find(deerId);
    check(killed, "one rifle shot killed the deer", killed ? 1.0 : 0.0);
    check(sim.hunting().kills(SpeciesId::Whitetail) == 1, "hunting counted the kill", sim.hunting().kills(SpeciesId::Whitetail));
    check(deer && deer->killedWith == combat::WeaponClass::Rifle, "killed with a rifle", deer ? double(deer->killedWith) : -1.0);

    // Skin it: walk up and hold E.
    if (deer) {
        const glm::vec3 c = deer->bones[wildlife::Chest].position;
        sim.dropPlayerAt(c.x + 1.2f, c.z, 0.0f);
    }
    run(sim, idle, 1.0f);
    SimInput skin;
    skin.hunting.interactHeld = true;
    run(sim, skin, 5.0f);
    const bool pelt = sim.hunting().pelts().size() == 1;
    check(pelt, "held E: skinned into a pelt", double(sim.hunting().pelts().size()));
    if (pelt)
        std::printf("    pelt: %s, $%d%s\n", sim.hunting().pelts()[0].name().c_str(), sim.hunting().pelts()[0].value,
                    sim.hunting().pelts()[0].poached ? " (poached: no licence)" : "");

    // Bass Ackwards: talk to Earl, sell, buy a licence and a bow.
    std::printf("At the counter:\n");
    const glm::vec3 counter = wc.storeCounter();
    const glm::vec2 front(std::sin(store->yaw), std::cos(store->yaw));
    sim.dropPlayerAt(counter.x + front.x * 1.2f, counter.z + front.y * 1.2f, store->yaw + 3.14159265f, counter.y + 1.5f);
    run(sim, idle, 1.0f);
    const float counterDist = glm::distance(sim.player().feet() + glm::vec3(0, 1, 0), counter);
    SimInput talk;
    talk.hunting.interact = true;
    sim.update(talk, Simulation::kStep);
    check(sim.hunting().storeOpen(), "E at the counter opens the store", counterDist);
    const int cash0 = sim.hunting().cash();
    SimInput pick;
    pick.hunting.menuPick = 0;
    sim.update(pick, Simulation::kStep);
    sim.update(idle, Simulation::kStep);
    const int cash1 = sim.hunting().cash();
    check(cash1 > cash0 && sim.hunting().pelts().empty(), "sold the pelt", cash1 - cash0);
    pick.hunting.menuPick = 1;
    sim.update(pick, Simulation::kStep);
    sim.update(idle, Simulation::kStep);
    check(sim.hunting().licence(), "bought a licence", sim.hunting().cash());
    pick.hunting.menuPick = 4;
    sim.update(pick, Simulation::kStep);
    sim.update(idle, Simulation::kStep);
    check(sim.combat().owned(combat::WeaponId::Bow), "bought the bow", sim.hunting().cash());

    // Old Ironjaw's country.
    std::printf("Ironjaw's den:\n");
    sim.wildlife().autoSpawn = true;
    const glm::vec2 near = den->position + glm::vec2(260.0f, 0.0f);
    sim.dropPlayerAt(near.x, near.y, 0.0f);
    bool legend = false;
    for (int i = 0; i < 5 * 60 && !legend; ++i) {
        sim.update(idle, Simulation::kStep);
        for (const auto& a : sim.wildlife().animals())
            legend = legend || a->legendary == 0;
    }
    check(legend, "Old Ironjaw is out there", legend ? 1.0 : 0.0);

    std::printf(g_failures == 0 ? "\nAll wildlife checks passed\n" : "\n%d wildlife check(s) FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
