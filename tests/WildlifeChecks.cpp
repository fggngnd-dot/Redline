// Headless wildlife and hunting checks on the real island (no window):
// the game's own simulation, out in the wild country.
//
//   * animals spawn around the player where they'd live (on land, out of
//     towns), several species of them;
//   * a herd notices a person running at it and flees;
//   * a rifle shot to the chest kills a deer (a ragdoll), and the hunting
//     code counts it;
//   * holding E over the carcass skins it into a pelt;
//   * at Ironback Outdoor's counter the pelt sells for cash, and a licence and a
//     bow can be bought;
//   * walking into Old Ironjaw's country brings out the legendary bear;
//   * every one of the 53 species builds a sound body (both levels of
//     detail, standing on the ground, a sane triangle count);
//   * Big Ernie's escapees (tigers, elephants...) never turn up near towns,
//     but do out in the back country;
//   * a rattlesnake coils when you walk up and bites if you keep coming;
//   * ostriches run from you; a tiger stalks and attacks; an elephant charges.
//
// Run RedlineWildlifeChecks; it prints what happened and returns non-zero
// if any check failed.

#include "Simulation.h"
#include "World.h"
#include "wild/WildCountry.h"
#include "wildlife/AnimalBody.h"
#include "wildlife/AnimalPack.h"
#include "wildlife/Ecology.h"
#include "wildlife/Rhythms.h"
#include "wildlife/Roadside.h"
#include "Cars.h"
#include "CarModels.h"
#include "hunting/Hunting.h"
#include "weather/WeatherSystem.h"
#include "wildlife/Wildlife.h"

#include <redline/Log.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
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
    run(sim, skin, 5.0f); // the first hold field dresses it (W7)
    check(deer && deer->dressed, "held E: field dressed it", deer && deer->dressed ? 1.0 : 0.0);
    run(sim, idle, 0.3f);
    run(sim, skin, 5.0f); // the second skins it
    const bool pelt = sim.hunting().pelts().size() == 1;
    check(pelt, "held E: skinned into a pelt", double(sim.hunting().pelts().size()));
    if (pelt)
        std::printf("    pelt: %s, $%d%s\n", sim.hunting().pelts()[0].name().c_str(), sim.hunting().pelts()[0].value,
                    sim.hunting().pelts()[0].poached ? " (poached: no licence)" : "");

    // Ironback Outdoor: talk to Earl, sell, buy a licence and a bow.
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

    // ---- The dense roster ----
    std::printf("Every species builds a body:\n");
    {
        int good = 0;
        size_t most = 0;
        std::string worst;
        for (int i = 0; i < wildlife::kSpeciesCount; ++i)
            for (int male = 0; male < 2; ++male) {
                wildlife::AnimalLook look;
                look.species = SpeciesId(i);
                look.male = male == 1;
                const wildlife::AnimalSkeleton sk(look);
                bool ok = true;
                for (int detailed = 0; detailed < 2; ++detailed) {
                    const redline::SkinnedMeshData m = wildlife::buildAnimalMesh(sk, detailed == 1);
                    const size_t tris = m.bindPose.indices.size() / 3;
                    if (detailed == 1 && tris > most) {
                        most = tris;
                        worst = wildlife::species(i).name;
                    }
                    ok = ok && tris > 200 && tris < 40000 && m.weights.size() == m.bindPose.vertices.size();
                    float lowest = 1e9f, highest = -1e9f;
                    for (const redline::Vertex& v : m.bindPose.vertices) {
                        ok = ok && std::isfinite(v.position.x) && std::isfinite(v.position.y) && std::isfinite(v.position.z) &&
                             std::isfinite(v.color.r);
                        lowest = std::min(lowest, v.position.y);
                        highest = std::max(highest, v.position.y);
                    }
                    // Standing on the ground (feet within a few cm of it), no taller than it should be.
                    ok = ok && lowest > -0.12f * sk.height() - 0.03f && lowest < 0.1f * sk.height() + 0.03f;
                    ok = ok && highest < sk.height() * 3.0f + 1.0f;
                    if (!ok) {
                        std::printf("    bad body: %s %s (lowest %.3f, highest %.3f, %zu tris)\n", wildlife::species(i).name,
                                    male ? "male" : "female", double(lowest), double(highest), tris);
                        break;
                    }
                }
                good += ok ? 1 : 0;
            }
        std::printf("    heaviest: %s, %zu triangles\n", worst.c_str(), most);
        check(good == wildlife::kSpeciesCount * 2, "all species, both sexes, both levels of detail", good);
        check(wildlife::kSpeciesCount >= 50, "a dense roster", wildlife::kSpeciesCount);
    }

    std::printf("Coats, eyes and noses (W1):\n");
    {
        // A whitetail grows hair (a sensible length, laid along the body) on its body,
        // not on its hooves; an alligator has none; every furred body has real eyes.
        auto coatOf = [](SpeciesId id, int& fur, int& eyes, int& wetNose, float& longest, bool& sane) {
            wildlife::AnimalLook look;
            look.species = id;
            const wildlife::AnimalSkeleton sk(look);
            const redline::SkinnedMeshData m = wildlife::buildAnimalMesh(sk, true);
            fur = eyes = wetNose = 0;
            longest = 0.0f;
            sane = true;
            for (const redline::Vertex& v : m.bindPose.vertices) {
                const int mat = int(v.material + 0.5f);
                if (mat == int(redline::Material::Fur)) {
                    ++fur;
                    const float len = redline::furLengthOf(v.layer);
                    longest = std::max(longest, len);
                    sane = sane && len > 0.0f && len < 0.4f && std::isfinite(v.uv.x) && std::isfinite(v.uv.y);
                }
                eyes += mat == int(redline::Material::Eye) ? 1 : 0;
                wetNose += mat == int(redline::Material::Blood) ? 1 : 0;
            }
        };
        int fur, eyes, nose;
        float longest;
        bool sane;
        coatOf(SpeciesId::Whitetail, fur, eyes, nose, longest, sane);
        check(fur > 1000 && sane && longest > 0.03f && longest < 0.12f, "a whitetail's coat: hair everywhere but hooves, eyes and nose",
              double(fur));
        check(eyes > 20 && nose > 10, "its eyes are real eyes and its nose is wet", double(eyes));
        coatOf(SpeciesId::BlackBear, fur, eyes, nose, longest, sane);
        check(sane && longest > 0.06f, "a black bear's coat is long and shaggy (m)", double(longest));
        coatOf(SpeciesId::Alligator, fur, eyes, nose, longest, sane);
        check(fur == 0, "an alligator has scales, not fur", double(fur));
        const wildlife::SpeciesInfo& deer = wildlife::species(SpeciesId::Whitetail);
        check(wildlife::coatShare(deer, 0.0f) < 0.5f && wildlife::coatShare(deer, 1.0f) == 1.0f,
              "a deer's summer coat is much shorter than its winter coat", double(wildlife::coatShare(deer, 0.0f)));
    }

    std::printf("Sculpted bodies (W2):\n");
    {
        // The whitetail's sculpted pack loads, faces outward, keeps the code-built eyes,
        // ears and hooves, and every skin vertex's weights add up to one.
        const wildlife::AnimalPack* pack = wildlife::animalPack(SpeciesId::Whitetail, true);
        check(pack != nullptr && pack->groups.size() >= 7, "the whitetail buck's sculpted body is found",
              pack ? double(pack->groups.size()) : 0.0);
        check(wildlife::animalPack(SpeciesId::Whitetail, false) != nullptr, "and the doe's", 0.0);
        if (pack) {
            double volume = 0.0;
            for (const auto& g : pack->groups)
                for (size_t i = 0; i + 2 < g.indices.size(); i += 3) {
                    const glm::vec3 a = g.positions[g.indices[i]], b = g.positions[g.indices[i + 1]],
                                    c = g.positions[g.indices[i + 2]];
                    volume += double(glm::dot(a, glm::cross(b, c))) / 6.0;
                }
            check(volume > 0.03 && volume < 0.2, "it faces outward, at a deer's size (m^3)", volume);
            wildlife::AnimalLook look;
            look.species = SpeciesId::Whitetail;
            look.male = true;
            const wildlife::AnimalSkeleton sk(look);
            const redline::SkinnedMeshData m = wildlife::buildAnimalMesh(sk, true);
            int eyes = 0, fur = 0;
            bool weightsOk = m.weights.size() == m.bindPose.vertices.size();
            for (size_t i = 0; i < m.bindPose.vertices.size() && weightsOk; ++i) {
                const int mat = int(m.bindPose.vertices[i].material + 0.5f);
                eyes += mat == int(redline::Material::Eye) ? 1 : 0;
                fur += mat == int(redline::Material::Fur) ? 1 : 0;
                float sum = 0.0f;
                for (float w : m.weights[i].weight)
                    sum += w;
                weightsOk = std::abs(sum - 1.0f) < 0.01f;
            }
            check(m.bindPose.vertices.size() > 12000 && eyes > 20 && fur > 10000, "the buck is built on it, eyes and fur and all",
                  double(m.bindPose.vertices.size()));
            check(weightsOk, "every vertex's skin weights add up to one", 0.0);
        }
        // Every sculpted pack in the repository loads, both sexes, and faces outward.
        int packs = 0, outward = 0;
        for (SpeciesId id : {SpeciesId::Whitetail, SpeciesId::MuleDeer, SpeciesId::Elk, SpeciesId::Wolf, SpeciesId::Coyote,
                             SpeciesId::RedFox, SpeciesId::GrayFox, SpeciesId::BlackBear, SpeciesId::Grizzly})
            for (bool male : {true, false}) {
                const wildlife::AnimalPack* p = wildlife::animalPack(id, male);
                if (!p)
                    continue;
                ++packs;
                double v = 0.0;
                for (const auto& g : p->groups)
                    for (size_t i = 0; i + 2 < g.indices.size(); i += 3)
                        v += double(glm::dot(g.positions[g.indices[i]],
                                             glm::cross(g.positions[g.indices[i + 1]], g.positions[g.indices[i + 2]]))) / 6.0;
                outward += v > 0.0 ? 1 : 0;
            }
        check(packs == 18 && outward == packs, "deer, elk, wolves, coyotes, foxes and bears all sculpted (packs)", double(packs));
        // Heads face forward: both eyes level, one each side (an old frame mix-up put one above the other).
        for (SpeciesId id : {SpeciesId::Whitetail, SpeciesId::Wolf, SpeciesId::BlackBear}) {
            wildlife::AnimalLook look;
            look.species = id;
            const wildlife::AnimalSkeleton sk(look);
            const redline::SkinnedMeshData m = wildlife::buildAnimalMesh(sk, true);
            glm::vec3 left(0.0f), right(0.0f);
            int nl = 0, nr = 0;
            for (const redline::Vertex& v : m.bindPose.vertices)
                if (int(v.material + 0.5f) == int(redline::Material::Eye)) {
                    if (v.position.x > 0.0f) { left += v.position; ++nl; }
                    else { right += v.position; ++nr; }
                }
            const bool level = nl > 0 && nr > 0 && std::abs(left.y / float(nl) - right.y / float(nr)) < 0.005f;
            check(level, std::string(wildlife::species(id).name) + ": eyes level, one each side", double(nl));
        }
    }

    std::printf("Feet on the ground (W3):\n");
    {
        // A deer standing across a 12 cm step (higher on its left): every hoof meets the
        // ground it stands on, and no bone stretches or shrinks.
        wildlife::AnimalLook look;
        look.species = SpeciesId::Whitetail;
        const wildlife::AnimalSkeleton sk(look);
        wildlife::AnimalPose pose;
        wildlife::AnimalMotion still;
        wildlife::animate(sk, still, pose);
        wildlife::AnimalBones bones;
        const glm::vec3 base(10.0f, 5.0f, 20.0f);
        const glm::quat facing(1, 0, 0, 0);
        wildlife::poseToWorld(sk, pose, base, facing, bones);
        auto ground = [](float x, float) { return x > 10.0f ? 5.12f : 5.0f; };
        wildlife::plantFeet(sk, base, facing, ground, bones);
        float worst = 0.0f, stretch = 0.0f;
        for (int u : {wildlife::FrontUpperL, wildlife::FrontUpperR, wildlife::HindUpperL, wildlife::HindUpperR}) {
            const auto& foot = bones[size_t(u + 2)];
            const glm::vec3 toe = foot.position + foot.rotation * (sk.end(u + 2) - sk.joint(u + 2));
            worst = std::max(worst, std::abs(toe.y - ground(toe.x, toe.z)));
            for (int k = 0; k < 2; ++k) {
                const float want = glm::length(sk.joint(u + k + 1) - sk.joint(u + k));
                const float got = glm::length(bones[size_t(u + k + 1)].position - bones[size_t(u + k)].position);
                stretch = std::max(stretch, std::abs(got - want));
            }
        }
        check(worst < 0.01f, "each hoof on its own ground across a step (m off)", worst);
        check(stretch < 0.002f, "legs bend, never stretch (m)", stretch);
    }

    std::printf("Days and seasons (W4):\n");
    {
        using namespace wildlife;
        const float nov12 = 316.0f, jun20 = 171.0f, jan15 = 15.0f, sep25 = 268.0f, jul19 = 200.0f;
        check(std::abs(sunrise(172.0f) - 4.25f) < 0.3f && std::abs(sunrise(355.0f) - 7.25f) < 0.3f,
              "sunrise ~4:15 in June, ~7:15 in December", sunrise(355.0f));
        const float dawn = activityAt(SpeciesId::Whitetail, sunrise(nov12) + 0.3f, nov12);
        const float noon = activityAt(SpeciesId::Whitetail, 13.0f, nov12);
        check(dawn > 0.8f && noon < 0.3f, "deer: up at first light, bedded at midday", dawn - noon);
        const float coonNight = activityAt(SpeciesId::Raccoon, 0.5f, jul19), coonNoon = activityAt(SpeciesId::Raccoon, 13.0f, jul19);
        check(coonNight > 0.7f && coonNoon < 0.2f, "raccoons: out at night", coonNight - coonNoon);
        check(rutAt(SpeciesId::Whitetail, nov12) > 0.9f && rutAt(SpeciesId::Whitetail, 182.0f) == 0.0f,
              "whitetail rut peaks mid November", rutAt(SpeciesId::Whitetail, nov12));
        check(rutAt(SpeciesId::Elk, sep25) > 0.9f && rutAt(SpeciesId::Elk, 335.0f) == 0.0f, "elk rut peaks late September",
              rutAt(SpeciesId::Elk, sep25));
        check(dormant(SpeciesId::BlackBear, jan15, -5.0f) > 0.9f && dormant(SpeciesId::BlackBear, jun20, 20.0f) == 0.0f,
              "black bears den all winter", dormant(SpeciesId::BlackBear, jan15, -5.0f));
        check(dormant(SpeciesId::Alligator, 200.0f, 5.0f) > 0.9f && dormant(SpeciesId::Alligator, 200.0f, 26.0f) == 0.0f,
              "gators lie low in the cold", dormant(SpeciesId::Alligator, 200.0f, 5.0f));
        check(youngAge(SpeciesId::Whitetail, jun20) >= 0.0f && youngAge(SpeciesId::Whitetail, 335.0f) < 0.0f,
              "spotted fawns in June, grown by December", youngAge(SpeciesId::Whitetail, jun20));
        {
            bool vJun = false, vMar = false, vOct = true;
            const float gJun = antlerGrowth(SpeciesId::Whitetail, jun20, vJun);
            const float gMar = antlerGrowth(SpeciesId::Whitetail, 60.0f, vMar);
            const float gOct = antlerGrowth(SpeciesId::Whitetail, 290.0f, vOct);
            check(gMar == 0.0f && vJun && gJun > 0.2f && gJun < 0.8f && gOct == 1.0f && !vOct,
                  "antlers: cast by March, half grown in velvet in June, hard by October", gJun);
        }
                check(winterPull(40.0f, 0.0f) > 0.7f && winterPull(220.0f, 0.0f) < 0.05f, "winter pulls elk down in February, not August",
              winterPull(40.0f, 0.0f));

        WildlifeSystem& w = sim.wildlife();
        sim.dropPlayerAt(meadow->position.x, meadow->position.y, 0.0f);
        run(sim, idle, 0.5f);
        WildlifeInputs in;
        in.player = sim.player().feet();
        auto stepFor = [&](float seconds) {
            for (int i = 0; i < int(seconds * 60.0f); ++i)
                w.step(*world, in, Simulation::kStep);
        };
        const glm::vec2 here = flat(in.player);

        // Midday in July: most of the deer and elk about are lying up.
        w.clear();
        w.autoSpawn = true;
        in.hour = 13.0f, in.dayOfYear = jul19, in.airC = 26.0f;
        stepFor(8.0f);
        int cervids = 0, bedded = 0;
        for (const auto& a : w.animals())
            if (a->species == SpeciesId::Whitetail || a->species == SpeciesId::Elk || a->species == SpeciesId::MuleDeer) {
                ++cervids;
                bedded += a->state == AnimalState::Rest ? 1 : 0;
            }
        check(cervids == 0 || bedded * 2 >= cervids, "midday in July: deer and elk mostly bedded", cervids ? double(bedded) / cervids : 1.0);

        // January in the snow: the bears are in their dens.
        int bears = 0, animals = 0;
        in.hour = 10.0f, in.dayOfYear = jan15, in.airC = -8.0f, in.snowDepth = 0.4f;
        for (const glm::vec2& at : {den->position, meadow->position, den->position + glm::vec2(-900.0f, 500.0f)}) {
            sim.dropPlayerAt(at.x, at.y, 0.0f);
            run(sim, idle, 0.2f);
            in.player = sim.player().feet();
            w.clear();
            stepFor(4.0f);
            for (const auto& a : w.animals()) {
                ++animals;
                bears += a->species == SpeciesId::BlackBear || a->species == SpeciesId::Grizzly ? 1 : 0;
            }
        }
        check(animals > 0 && bears == 0, "January: no bears out of their dens", bears);
        in.snowDepth = 0.0f;
        sim.dropPlayerAt(meadow->position.x, meadow->position.y, 0.0f);
        run(sim, idle, 0.2f);
        in.player = sim.player().feet();

        // June: does with fawns at heel, and the fawns keep up with them.
        w.clear();
        w.autoSpawn = false;
        in.hour = 7.0f, in.dayOfYear = jun20, in.airC = 18.0f;
        stepFor(0.1f); // the system picks up the date
        // (Some summer groups are bachelor bucks: try a few herds.)
        int fawns = 0;
        for (int tries = 0; tries < 4 && fawns == 0; ++tries) {
            w.clear();
            w.spawnGroup(*world, SpeciesId::Whitetail, here + glm::vec2(25.0f, 0.0f), 5);
            for (const auto& a : w.animals())
                fawns += a->mother != 0 ? 1 : 0;
        }
        check(fawns > 0, "June: does have fawns with them", fawns);
        bool smaller = true;
        for (const auto& a : w.animals())
            if (a->mother)
                smaller = smaller && w.build(a->build).skeleton.height() < 0.7f * species(SpeciesId::Whitetail).shoulderHeight;
        check(smaller, "fawns stand well under a doe's height", fawns);
        stepFor(40.0f);
        float farthest = 0.0f;
        for (const auto& a : w.animals())
            if (a->mother)
                if (const Animal* m = w.find(a->mother))
                {
                    farthest = std::max(farthest, glm::distance(flat(a->position), flat(m->position)));
                    if (std::getenv("TIGER_DEBUG"))
                        std::printf("    fawn %s, mother %s, %.1f m\n", wildlife::stateName(a->state), wildlife::stateName(m->state),
                                    double(glm::distance(flat(a->position), flat(m->position))));
                }
        check(farthest < 12.0f, "40 s later every fawn is still at its mother's heel (m)", farthest);

        // November 12: two bucks in the rut meet, square up, and one gives way.
        w.clear();
        in.hour = 7.0f, in.dayOfYear = nov12, in.airC = 4.0f;
        stepFor(0.1f);
        const uint32_t b1 = w.spawn(*world, SpeciesId::Whitetail, here + glm::vec2(30.0f, 0.0f), 1.57f, true);
        const uint32_t b2 = w.spawn(*world, SpeciesId::Whitetail, here + glm::vec2(42.0f, 0.0f), -1.57f, true);
        bool sparred = false, settled = false;
        for (int i = 0; i < 90 * 60 && !settled; ++i) {
            w.step(*world, in, Simulation::kStep);
            const Animal* x = w.find(b1);
            const Animal* y = w.find(b2);
            if (!x || !y)
                break;
            const bool now = x->state == AnimalState::Spar && y->state == AnimalState::Spar;
            sparred = sparred || now;
            settled = sparred && !now && (x->state == AnimalState::Flee || y->state == AnimalState::Flee);
        }
        check(sparred, "rutting bucks square up and lock antlers", sparred ? 1.0 : 0.0);
        check(settled, "and one gives way and runs", settled ? 1.0 : 0.0);
        const Animal* buck = w.find(b1);
        check(buck && buck->rut > 0.9f, "a buck is deep in the rut in mid November", buck ? buck->rut : 0.0);
        w.clear();
        w.autoSpawn = true;
    }

    std::printf("Carcasses and scavengers (W5):\n");
    {
        using namespace wildlife;
        check(decayRate(30.0f) > 1.5f && std::abs(decayRate(20.0f) - 1.0f) < 0.01f && decayRate(5.0f) < 0.5f &&
                  decayRate(-10.0f) < 0.05f,
              "rot runs fast in the heat, crawls in the cold, stops frozen", decayRate(30.0f));
        check(carcassStage(30.0f) == CarcassStage::Bloated && carcassStage(400.0f) == CarcassStage::Remains,
              "a day and a bit: bloated; a couple of weeks: dried remains", 0.0);
        WildlifeSystem& w = sim.wildlife();
        sim.dropPlayerAt(meadow->position.x, meadow->position.y, 0.0f);
        run(sim, idle, 0.3f);
        WildlifeInputs in;
        in.player = sim.player().feet();
        const glm::vec2 here = flat(in.player);
        auto stepFor = [&](float seconds) {
            for (int i = 0; i < int(seconds * 60.0f); ++i)
                w.step(*world, in, Simulation::kStep);
        };
        // A deer dead 120 m off at night in October: something comes for it.
        w.clear();
        w.autoSpawn = false;
        in.hour = 23.0f, in.dayOfYear = 290.0f, in.airC = 8.0f;
        stepFor(0.1f);
        const uint32_t deer = w.spawn(*world, SpeciesId::Whitetail, here + glm::vec2(120.0f, 0.0f), 0.0f, false);
        w.hurt(*w.find(deer), Chest, 500.0f, glm::vec3(0.0f), w.find(deer)->position, combat::WeaponClass::Rifle, false);
        check(w.find(deer) && w.find(deer)->state == AnimalState::Dead, "a deer lies dead in the meadow", 0.0);
        w.find(deer)->decay = 3.0f;
        uint32_t who = 0;
        bool fed = false;
        for (int i = 0; i < 600 * 60 && !fed; ++i) { // a badger from 160 m off takes a while
            w.step(*world, in, Simulation::kStep);
            for (const auto& a : w.animals())
                if (a->scavenging == deer) {
                    who = a->id;
                    fed = fed || a->state == AnimalState::Feed;
                    if (std::getenv("W5_DEBUG") && i % 600 == 0)
                        std::printf("    t=%d %s %s dist %.1f\n", i / 60, species(a->species).name, stateName(a->state),
                                    double(glm::distance(a->position, w.find(deer)->position)));
                }
        }
        const Animal* eater = who ? w.find(who) : nullptr;
        check(who != 0, eater ? std::string("a scavenger comes to it in the night: ") + species(eater->species).name
                              : std::string("a scavenger comes to it in the night"), who ? 1.0 : 0.0);
        check(fed, "and starts to eat", fed ? 1.0 : 0.0);
        stepFor(60.0f);
        const Animal* body = w.find(deer);
        check(body && body->eaten > 0.0f, "the carcass is getting eaten (share)", body ? body->eaten : 0.0);
        // A summer afternoon: turkey vultures find it and circle.
        w.clear();
        in.hour = 13.0f, in.dayOfYear = 200.0f, in.airC = 27.0f;
        stepFor(0.1f);
        const uint32_t deer2 = w.spawn(*world, SpeciesId::Whitetail, here + glm::vec2(140.0f, 30.0f), 0.0f, false);
        w.hurt(*w.find(deer2), Chest, 500.0f, glm::vec3(0.0f), w.find(deer2)->position, combat::WeaponClass::Rifle, false);
        w.find(deer2)->decay = 8.0f;
        w.scavengers = true;
        int vultures = 0;
        for (int i = 0; i < 300 * 60 && vultures == 0; ++i) { // (a 40% chance every 10-20 s)
            w.step(*world, in, Simulation::kStep);
            for (const Bird& b : w.birds())
                vultures += b.kind == BirdKind::Vulture && glm::distance(flat(b.position), flat(w.find(deer2)->position)) < 160.0f ? 1 : 0;
        }
        check(vultures > 0, "July: turkey vultures come to a carcass", vultures);
        // Heat rots it: a few game days in July and it's well gone.
        const float before = w.find(deer2)->decay;
        stepFor(30.0f);
        const float perHour = (w.find(deer2)->decay - before) / (30.0f / kGameHourSeconds);
        check(perHour > 1.4f, "rotting faster than a 20 C day in the July heat (x)", perHour);
        w.clear();
        w.autoSpawn = true;
    }

    std::printf("Big Ernie's escapees keep to the back country:\n");
    {
        sim.wildlife().autoSpawn = true;
        sim.wildlife().clear();
        // Just outside a town: nothing exotic.
        int exoticNearTown = 0, nearTown = 0;
        for (const Settlement& st : world->settlements()) {
            if (st.isCity)
                continue;
            const glm::vec2 at = st.centre + glm::vec2(st.radius + 250.0f, 0.0f);
            sim.dropPlayerAt(at.x, at.y, 0.0f);
            sim.wildlife().clear();
            run(sim, idle, 4.0f);
            for (const auto& a : sim.wildlife().animals()) {
                ++nearTown;
                exoticNearTown += wildlife::species(a->species).exotic ? 1 : 0;
            }
        }
        check(nearTown > 0 && exoticNearTown == 0, "none near the towns", exoticNearTown);
        // Deep in the Ironbacks and the far woods: some.
        int exotic = 0, seen = 0;
        std::set<int> exoticKinds;
        const glm::vec2 spots[] = {den->position, meadow->position, den->position + glm::vec2(-900.0f, 500.0f),
                                   meadow->position + glm::vec2(700.0f, -900.0f), den->position + glm::vec2(400.0f, 1200.0f)};
        for (const glm::vec2& at : spots) {
            sim.dropPlayerAt(at.x, at.y, 0.0f);
            sim.wildlife().clear();
            run(sim, idle, 5.0f);
            for (const auto& a : sim.wildlife().animals()) {
                ++seen;
                if (wildlife::species(a->species).exotic) {
                    ++exotic;
                    exoticKinds.insert(int(a->species));
                }
            }
        }
        std::printf("    %d of %d animals out there were escapees, %zu kinds\n", exotic, seen, exoticKinds.size());
        check(exotic > 0, "some out in the back country", exotic);
    }

    sim.wildlife().autoSpawn = false;
    sim.dropPlayerAt(meadow->position.x, meadow->position.y, 0.0f);
    sim.wildlife().clear();
    run(sim, idle, 0.5f);

    std::printf("A rattlesnake in the grass:\n");
    {
        const glm::vec3 f0 = sim.player().feet();
        const float y0 = sim.player().yaw();
        const glm::vec2 fw(std::sin(y0), std::cos(y0));
        sim.wildlife().spawnSnake(*world, wildlife::SnakeKind::TimberRattler, flat(f0) + fw * 12.0f, y0);
        const float health0 = sim.hunting().playerHealth();
        SimInput walk;
        walk.move = {0.0f, 1.0f};
        walk.cameraYaw = std::atan2(fw.x, -fw.y);
        bool coiled = false;
        for (int i = 0; i < 10 * 60; ++i) {
            sim.update(walk, Simulation::kStep);
            for (const wildlife::Snake& sn : sim.wildlife().snakes())
                coiled = coiled || sn.state == wildlife::SnakeState::Coil;
            if (sim.hunting().playerHealth() < health0)
                break;
        }
        check(coiled, "it coiled and rattled", coiled ? 1.0 : 0.0);
        check(sim.hunting().playerHealth() < health0, "and bit when you kept coming", double(health0 - sim.hunting().playerHealth()));
        run(sim, idle, 6.0f); // the venom works
        std::printf("    health after the venom: %.0f\n", double(sim.hunting().playerHealth()));
        sim.wildlife().clear();
    }

    std::printf("Ostriches run for it:\n");
    {
        run(sim, idle, 30.0f); // heal up
        const glm::vec3 f0 = sim.player().feet();
        const float y0 = sim.player().yaw();
        const glm::vec2 fw(std::sin(y0), std::cos(y0));
        sim.wildlife().spawnFlock(*world, wildlife::BirdKind::Ostrich, flat(f0) + fw * 22.0f, 4, true);
        SimInput go;
        go.move = {0.0f, 1.0f};
        go.sprint = true;
        go.cameraYaw = std::atan2(fw.x, -fw.y);
        float fastest = 0.0f;
        for (int i = 0; i < 5 * 60; ++i) {
            sim.update(go, Simulation::kStep);
            for (const wildlife::Bird& b : sim.wildlife().birds())
                if (b.kind == wildlife::BirdKind::Ostrich)
                    fastest = std::max(fastest, b.walkSpeed);
        }
        check(fastest > 8.0f, "ran off at speed (m/s)", fastest);
        sim.wildlife().clear();
    }

    std::printf("A tiger stalks you:\n");
    {
        sim.godMode = false;
        const glm::vec3 f0 = sim.player().feet();
        const float y0 = sim.player().yaw();
        const glm::vec2 fw(std::sin(y0), std::cos(y0));
        const float hour0 = sim.hourOfDay();
        sim.setHourOfDay(22.0f); // big cats hunt by night; at noon they lie up (W4)
        // Downwind of you, so it gets your scent (where the wind is when the check runs depends on
        // how long the checks before it took).
        const glm::vec2 wnd = glm::length(sim.wildlife().wind()) > 0.01f ? glm::normalize(sim.wildlife().wind()) : fw;
        sim.wildlife().spawnGroup(*world, SpeciesId::Tiger, flat(f0) + wnd * 35.0f, 1);
        bool hunted = false, attacked = false;
        for (int i = 0; i < 25 * 60 && !attacked; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const auto& a : sim.wildlife().animals())
                if (a->species == SpeciesId::Tiger) {
                    hunted = hunted || ((a->state == AnimalState::Stalk || a->state == AnimalState::Chase) && a->targetPlayer);
                    attacked = attacked || a->state == AnimalState::Attack;
                    if (std::getenv("TIGER_DEBUG") && i % 60 == 0)
                        std::printf("    t=%d %s d=%.1f act=%.2f dens %.2f kind %d h %.1f player dens %.2f kind %d noticed %.1f\n", i / 60, wildlife::stateName(a->state),
                                    double(glm::distance(a->position, sim.player().feet())), double(a->activity),
                                    double(world->density(flat(a->position))), int(world->blockKind(world->blockX(a->position.x), world->blockZ(a->position.z))),
                                    double(world->groundHeight(flat(a->position))), double(world->density(flat(sim.player().feet()))),
                                    int(world->blockKind(world->blockX(sim.player().feet().x), world->blockZ(sim.player().feet().z))), double(a->sinceNoticed));
                }
        }
        check(hunted, "it came for you", hunted ? 1.0 : 0.0);
        check(attacked, "and attacked", attacked ? 1.0 : 0.0);
        sim.setHourOfDay(hour0);
        sim.wildlife().clear();
        run(sim, idle, 3.0f);
    }

    std::printf("An elephant charges:\n");
    {
        const glm::vec3 f0 = sim.player().feet();
        const float y0 = sim.player().yaw();
        const glm::vec2 fw(std::sin(y0), std::cos(y0));
        sim.wildlife().spawnGroup(*world, SpeciesId::Elephant, flat(f0) + fw * 18.0f, 1);
        bool charged = false;
        SimInput walk;
        walk.move = {0.0f, 1.0f};
        walk.cameraYaw = std::atan2(fw.x, -fw.y);
        for (int i = 0; i < 10 * 60 && !charged; ++i) {
            sim.update(walk, Simulation::kStep);
            for (const auto& a : sim.wildlife().animals())
                charged = charged || (a->species == SpeciesId::Elephant && (a->state == AnimalState::Chase || a->state == AnimalState::Attack));
        }
        check(charged, "too close: it charged", charged ? 1.0 : 0.0);
    }


    std::printf("Roads and towns (W6):\n");
    {
        sim.godMode = true;
        using namespace wildlife;
        const float nov = crossingMonth(SpeciesId::Whitetail, 320.0f), apr = crossingMonth(SpeciesId::Whitetail, 105.0f);
        check(nov > 3.0f * apr, "deer cross roads most in November (vs April)", nov / apr);
        const float dusk = crossingHour(SpeciesId::Whitetail, sunset(300.0f) + 0.9f, 300.0f);
        const float noon = crossingHour(SpeciesId::Whitetail, 12.5f, 300.0f);
        check(dusk > 5.0f * noon, "...and in the hour or two after sunset (vs noon)", dusk / noon);
        check(crossingMonth(SpeciesId::SnappingTurtle, 160.0f) > 10.0f * crossingMonth(SpeciesId::SnappingTurtle, 30.0f),
              "turtles cross in June", crossingMonth(SpeciesId::SnappingTurtle, 160.0f));

        // A straight, level stretch of country road near the meadow.
        glm::vec2 roadAt{0.0f};
        bool haveRoad = false;
        const int mbx = world->blockX(meadow->position.x), mbz = world->blockZ(meadow->position.y);
        for (int r = 0; r < 30 && !haveRoad; ++r)
            for (int dz = -r; dz <= r && !haveRoad; ++dz)
                for (int dx = -r; dx <= r && !haveRoad; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r)
                        continue;
                    const int bx = mbx + dx, line = mbz + dz;
                    if (world->roadX(bx, line) != RoadKind::Country || world->roadX(bx + 1, line) != RoadKind::Country ||
                        world->roadX(bx - 1, line) != RoadKind::Country)
                        continue;
                    const glm::vec2 c(world->origin().x + (float(bx) + 0.5f) * world->pitch(),
                                      world->origin().y + float(line) * world->pitch() + world->roadWidth() * 0.5f);
                    const float h0 = world->groundHeight(c - glm::vec2(80.0f, 0.0f)), h1 = world->groundHeight(c + glm::vec2(30.0f, 0.0f));
                    if (std::abs(h1 - h0) > 6.0f || world->density(c) > 0.06f)
                        continue;
                    roadAt = c;
                    haveRoad = true;
                }
        check(haveRoad, "found a country road", haveRoad ? 1.0 : 0.0);
        if (haveRoad) {
            const RoadSpot rs = nearestRoad(*world, roadAt + glm::vec2(0.0f, 25.0f), 60.0f);
            check(rs.found && std::abs(rs.distance - 25.0f) < 1.0f, "the nearest road is 25 m off", rs.distance);
            check(onRoad(*world, roadAt) && !onRoad(*world, roadAt + glm::vec2(0.0f, 20.0f)), "on it, and off it", 1.0);

            // Night: a car coming down the road, a deer standing in the lane.
            const float hour0 = sim.hourOfDay();
            sim.setHourOfDay(21.5f);
            sim.setNight(true); // (main turns the lights on by the clock)
            sim.setDaylight(0.05f);
            sim.cars().setAmbient(0.05f, false); // (and the player's automatic headlights read the dark)
            sim.dropPlayerAt(roadAt.x - 90.0f, roadAt.y + 30.0f, 0.0f);
            sim.wildlife().clear();
            run(sim, idle, 1.0f);
            const glm::vec2 carAt = roadAt - glm::vec2(90.0f, 1.8f);
            Car* car = sim.cars().spawn(0, 7u, glm::vec3(carAt.x, world->groundHeight(carAt) + 0.8f, carAt.y), 1.5707963f);
            check(car != nullptr, "a car on the road", car ? 1.0 : 0.0);
            if (car) {
                sim.putPlayerInCar(*car);
                const uint32_t deer = sim.wildlife().spawn(*world, SpeciesId::Whitetail, roadAt - glm::vec2(0.0f, 1.8f), 0.0f, false);
                run(sim, idle, 1.0f);
                if (Animal* d = sim.wildlife().find(deer)) {
                    d->state = AnimalState::Graze;
                    d->stateTime = -60.0f; // stays put, head down in the road
                }
                SimInput drive;
                drive.drive.throttle = 0.55f;
                bool froze = false, bolted = false, hit = false, seenByDrivers = false;
                for (int i = 0; i < 14 * 60; ++i) {
                    sim.update(drive, Simulation::kStep);
                    const Animal* d = sim.wildlife().find(deer);
                    if (!d)
                        break;
                    if (std::getenv("W6_DEBUG") && i % 20 == 0)
                        std::printf("    t=%.2f %s dist %.1f paved %d road %.1f car v %.1f lights %d\n", double(i) / 60.0,
                                    stateName(d->state), double(glm::distance(d->position, car->current.position)), int(d->paved),
                                    double(d->roadDistance), double(glm::length(car->vehicle->state().velocity)), int(car->headlights));
                    froze = froze || d->state == AnimalState::Freeze;
                    bolted = bolted || (froze && d->state == AnimalState::Flee);
                    hit = hit || (d->state == AnimalState::Dead && d->roadkill);
                    if (!seenByDrivers && d->state != AnimalState::Dead) {
                        std::vector<RoadAnimal> ra;
                        sim.wildlife().roadObstacles(ra);
                        seenByDrivers = !ra.empty();
                    }
                    if (hit || (bolted && i > 6 * 60))
                        break;
                }
                std::printf("    froze %d, bolted %d, hit %d, car damage %.3f, dents %zu\n", int(froze), int(bolted), int(hit),
                            double(car->damage), car->dents.size());
                check(froze, "the deer froze in the headlights", froze ? 1.0 : 0.0);
                check(bolted || hit, "then bolted, or was hit", bolted ? 1.0 : hit ? 2.0 : 0.0);
                // In daylight, one steps out right in front of the car: no time to do anything.
                if (!hit) {
                    sim.setHourOfDay(12.0f);
                    sim.setNight(false);
            sim.setDaylight(1.0f);
            sim.cars().setAmbient(1.0f, false);
                    sim.setDaylight(1.0f);
                    sim.cars().setAmbient(1.0f, false);
                    for (int i = 0; i < 3 * 60 && glm::length(car->vehicle->state().velocity) < 18.0f; ++i)
                        sim.update(drive, Simulation::kStep);
                    const glm::vec3 cf = car->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
                    const glm::vec2 ahead = flat(car->current.position) + glm::vec2(cf.x, cf.z) * 9.0f;
                    const uint32_t buck = sim.wildlife().spawn(*world, SpeciesId::Whitetail, ahead, 1.5707963f, true);
                    for (int i = 0; i < 2 * 60; ++i) {
                        sim.update(drive, Simulation::kStep);
                        const Animal* d = sim.wildlife().find(buck);
                        hit = hit || (d && d->state == AnimalState::Dead && d->roadkill);
                    }
                    std::printf("    stepped out in front: hit %d, car damage %.3f, dents %zu\n", int(hit), double(car->damage),
                                car->dents.size());
                }
                check(hit, "a deer stepping out in front gets hit", hit ? 1.0 : 0.0);
                check(!hit || !car->dents.empty(), "a deer strike dents the car", double(car->dents.size()));
                check(seenByDrivers, "drivers see a deer standing in the road", seenByDrivers ? 1.0 : 0.0);
            }
            sim.setHourOfDay(hour0);
            sim.setNight(false);
            SimInput stop;
            stop.drive.brake = 1.0f;
            run(sim, stop, 9.0f);
            SimInput out;
            out.enterExit = true;
            sim.update(out, Simulation::kStep);
            run(sim, idle, 1.0f);
            sim.wildlife().clear();

            // Crossings: at dusk in November, deer near a road head over it.
            sim.setHourOfDay(sunset(std::max(sim.wildlife().dayOfYear(), 1.0f)) + 0.8f);
            int crossings = 0;
            for (int g = 0; g < 12; ++g) {
                const uint32_t id = sim.wildlife().spawn(*world, SpeciesId::Whitetail, roadAt + glm::vec2(float(g) * 12.0f - 60.0f, 32.0f),
                                                         0.0f, g % 2 == 0);
                (void)id;
            }
            int over = 0;
            for (int i = 0; i < 300 * 60 && over == 0; ++i) { // deer drift over at a browsing walk: give them a few minutes
                sim.update(idle, Simulation::kStep);
                if (i % 60 == 0)
                    for (const auto& a : sim.wildlife().animals())
                        if (a->state != AnimalState::Dead && a->position.z < roadAt.y - world->roadWidth() * 0.5f)
                            ++over;
                if (i % 30 == 0)
                    for (const auto& a : sim.wildlife().animals())
                        if (a->crossing)
                            ++crossings;
            }
            over = 0;
            if (std::getenv("W6_DEBUG"))
                for (const auto& a : sim.wildlife().animals())
                    std::printf("    deer %u %s dz %.1f goal dz %.1f crossing %d\n", a->id, stateName(a->state),
                                double(a->position.z - roadAt.y), double(a->goal.y - roadAt.y), int(a->crossing));
            for (const auto& a : sim.wildlife().animals())
                if (a->state != AnimalState::Dead && a->position.z < roadAt.y - world->roadWidth() * 0.5f)
                    ++over;
            std::printf("    crossing samples %d, %d deer now across the road\n", crossings, over);
            check(crossings > 0 && over > 0, "deer crossed the road at dusk", over);
            sim.wildlife().clear();
            sim.setHourOfDay(hour0);

            // Roadkill along the roads.
            sim.wildlife().autoSpawn = true;
            sim.wildlife().maxAnimals = 0; // (just the dead)
            sim.wildlife().townWildlife = false;
            run(sim, idle, 75.0f);
            int dead = 0, onPavement = 0;
            std::set<int> deadKinds;
            for (const auto& a : sim.wildlife().animals())
                if (a->state == AnimalState::Dead && a->roadkill) {
                    ++dead;
                    deadKinds.insert(int(a->species));
                    onPavement += onRoad(*world, flat(a->position), 3.5f) ? 1 : 0;
                }
            std::printf("    %d roadkill of %zu kinds\n", dead, deadKinds.size());
            check(dead > 0, "roadkill lies along the roads", dead);
            check(onPavement == dead, "all of it on or by the road", onPavement);
            sim.wildlife().autoSpawn = false;
            sim.wildlife().maxAnimals = 64;
            sim.wildlife().townWildlife = true;
            sim.wildlife().clear();
        }

        // Town wildlife: Shy Town at night has raccoons and possums, never in a building.
        {
            glm::vec2 townAt{0.0f};
            bool found = false;
            // A built-up stretch of Shy Town on dry land, not downtown.
            for (const Settlement& st : world->settlements()) {
                if (!st.isCity || found)
                    continue;
                const int cbx = world->blockX(st.centre.x), cbz = world->blockZ(st.centre.y);
                for (int r = 3; r < 60 && !found; ++r)
                    for (int dz = -r; dz <= r && !found; ++dz)
                        for (int dx = -r; dx <= r && !found; ++dx) {
                            if (std::max(std::abs(dx), std::abs(dz)) != r)
                                continue;
                            const int bx = cbx + dx, bz = cbz + dz;
                            if (bx < 0 || bz < 0 || bx >= world->blocksPerSide() || bz >= world->blocksPerSide())
                                continue;
                            const glm::vec2 p = world->blockMin(bx, bz) + glm::vec2(world->settings().blockSize * 0.5f);
                            const float d = world->density(p);
                            if (world->blockKind(bx, bz) == BlockKind::Park && d > 0.1f && d < 0.75f && world->groundHeight(p) > -0.5f &&
                                !world->island().inlandWater(p)) {
                                townAt = p;
                                found = true;
                            }
                        }
            }
            if (!found) {
                int parks = 0, cities = 0;
                for (const Settlement& st : world->settlements())
                    cities += st.isCity ? 1 : 0;
                for (int bz = 0; bz < world->blocksPerSide(); ++bz)
                    for (int bx = 0; bx < world->blocksPerSide(); ++bx)
                        parks += world->blockKind(bx, bz) == BlockKind::Park ? 1 : 0;
                std::printf("    (%d cities, %d park blocks)\n", cities, parks);
            }
            check(found, "a park in Shy Town", found ? 1.0 : 0.0);
            if (found) {
                sim.setHourOfDay(23.0f);
                sim.dropPlayerAt(townAt.x, townAt.y, 0.0f);
                sim.wildlife().clear();
                sim.wildlife().autoSpawn = true;
                run(sim, idle, 30.0f);
                int townies = 0, badSpots = 0;
                std::set<int> townKinds;
                for (const auto& a : sim.wildlife().animals())
                    if (a->urban && a->state != AnimalState::Dead) {
                        ++townies;
                        townKinds.insert(int(a->species));
                        const glm::vec2 p = flat(a->position);
                        const BlockKind k = world->blockKind(world->blockX(p.x), world->blockZ(p.y));
                        const glm::vec2 local = p - world->origin() - glm::vec2(float(world->blockX(p.x)), float(world->blockZ(p.y))) * world->pitch();
                        const float edge = world->roadWidth() + world->settings().sidewalkWidth + 1.2f;
                        const bool open = k == BlockKind::Park || k == BlockKind::Shore || k == BlockKind::River || k == BlockKind::Corridor ||
                                          local.x < edge || local.y < edge || local.x > world->pitch() - edge + 0.2f ||
                                          local.y > world->pitch() - edge + 0.2f || world->density(p) <= 0.06f;
                        badSpots += open ? 0 : 1;
                    }
                std::printf("    %d town animals of %zu kinds at 11 PM\n", townies, townKinds.size());
                check(townies > 0, "wildlife in the city at night", townies);
                check(badSpots == 0, "none inside a building's lot", badSpots);
                sim.wildlife().autoSpawn = false;
                sim.wildlife().clear();
                sim.setHourOfDay(12.0f);
            }
        }
    }

    std::printf("Hunting depth (W7):\n");
    {
        using namespace wildlife;
        sim.godMode = true;
        sim.wildlife().autoSpawn = false;
        sim.dropPlayerAt(meadow->position.x, meadow->position.y, 0.0f);
        sim.wildlife().clear();
        run(sim, idle, 1.0f);
        check(sim.hunting().date().dayOfYear == std::clamp(int(sim.weather().dayOfYear()), 1, 365),
              "the hunting calendar is the weather's", double(sim.hunting().date().dayOfYear));
        // Grades: most deer ordinary, some fine, a few exceptional.
        int grades[4] = {0, 0, 0, 0};
        for (int i = 0; i < 300; ++i) {
            const uint32_t id = sim.wildlife().spawn(*world, SpeciesId::Whitetail, flat(sim.player().feet()) + glm::vec2(40.0f, 0.0f), 0.0f, i % 2 == 0);
            if (const Animal* a = sim.wildlife().find(id))
                ++grades[std::clamp(a->grade, 1, 3)];
            sim.wildlife().removeCarcass(id); // (not dead: just tidy them)
        }
        sim.wildlife().clear();
        std::printf("    grades of 300 deer: %d one-star, %d two-star, %d three-star\n", grades[1], grades[2], grades[3]);
        check(grades[1] > grades[3] && grades[3] > 15, "1-star common, 3-star rare", grades[3]);

        // A buck shot dead at your feet: tap E to drag it.
        const glm::vec3 f0 = sim.player().feet();
        const float y0 = sim.player().yaw();
        const glm::vec2 fw(std::sin(y0), std::cos(y0));
        const uint32_t buck = sim.wildlife().spawnCarcass(*world, SpeciesId::Whitetail, flat(f0) + fw * 1.6f, y0, 1.0f, 0.0f, false);
        if (Animal* b = sim.wildlife().find(buck)) {
            b->killedByPlayer = true;
            b->grade = 3;
            b->cleanKill = true;
            b->hits = 1;
            b->killedWith = combat::WeaponClass::Rifle;
        }
        run(sim, idle, 0.5f);
        SimInput tap;
        tap.hunting.interact = tap.hunting.interactHeld = true;
        sim.update(tap, Simulation::kStep);
        run(sim, idle, 0.2f);
        check(sim.hunting().dragging() == buck, "a tap of E takes hold of the buck", double(sim.hunting().dragging()));
        check(sim.hunting().burden() > 0.2f, "it's heavy going", sim.hunting().burden());
        SimInput walk;
        walk.move = {0.0f, 1.0f};
        walk.cameraYaw = std::atan2(fw.x, -fw.y);
        const glm::vec3 start = sim.player().feet();
        run(sim, walk, 6.0f);
        const float walked = glm::distance(flat(sim.player().feet()), flat(start));
        const Animal* b = sim.wildlife().find(buck);
        const float behind = b ? glm::distance(flat(b->position), flat(sim.player().feet())) : 99.0f;
        std::printf("    walked %.1f m dragging it, it's %.1f m behind\n", double(walked), double(behind));
        check(walked > 4.0f && behind < 3.0f, "dragged along behind you", behind);

        // A pickup: into the bed, and it rides along.
        int pickupModel = -1;
        for (size_t i = 0; i < carCatalogue().size() && pickupModel < 0; ++i)
            if (carCatalogue()[i].bed && carCatalogue()[i].style == BodyStyle::Pickup && carCatalogue()[i].livery == Livery::None)
                pickupModel = int(i);
        check(pickupModel >= 0, "there's a pickup truck", pickupModel);
        if (pickupModel >= 0 && b) {
            // Park it a few metres ahead, tail toward the player.
            const glm::vec3 me = sim.player().feet();
            const float py = sim.player().yaw();
            const glm::vec2 pf(std::sin(py), std::cos(py));
            const glm::vec2 truckAt = flat(me) + pf * 5.6f;
            Car* truck = sim.cars().spawn(pickupModel, 3u, glm::vec3(truckAt.x, world->groundHeight(truckAt) + 1.0f, truckAt.y), py);
            run(sim, idle, 2.0f);
            SimInput press;
            press.hunting.interact = press.hunting.interactHeld = true;
            bool loaded = false;
            for (int i = 0; i < 4 * 60 && !loaded && truck; ++i) {
                // Step up to the tailgate.
                sim.update(walk, Simulation::kStep);
                if (sim.hunting().prompt().find("truck bed") != std::string::npos) {
                    sim.update(press, Simulation::kStep);
                    run(sim, idle, 0.1f);
                    const Animal* x = sim.wildlife().find(buck);
                    loaded = x && x->inCar == truck->id;
                }
            }
            check(loaded, "loaded it into the truck bed", loaded ? 1.0 : 0.0);
            if (loaded && truck) {
                const Animal* x = sim.wildlife().find(buck);
                const glm::vec3 rel0 = glm::inverse(truck->current.rotation) * (x->position - truck->current.position);
                std::printf("    the buck lies %.2f m above the ground in the bed (deck %.2f m)\n",
                            double(x->position.y - world->groundHeight(flat(x->position))), double(carCatalogue()[size_t(pickupModel)].deckHeight));
                sim.putPlayerInCar(*truck);
                SimInput go;
                go.drive.throttle = 0.5f;
                run(sim, go, 4.0f);
                const glm::vec3 rel1 = glm::inverse(truck->current.rotation) * (x->position - truck->current.position);
                std::printf("    truck drove %.1f m/s, the buck stayed %.2f m from its spot in the bed (bed height %.2f m)\n",
                            double(glm::length(truck->vehicle->state().velocity)), double(glm::distance(rel0, rel1)), double(rel0.y));
                check(glm::distance(rel0, rel1) < 0.05f && glm::length(truck->vehicle->state().velocity) > 3.0f, "it rides along in the bed",
                      glm::distance(rel0, rel1));
                SimInput stop;
                stop.drive.brake = 1.0f;
                run(sim, stop, 5.0f);
                SimInput out;
                out.enterExit = true;
                sim.update(out, Simulation::kStep);
                run(sim, idle, 1.0f);
                // Whole, a fresh clean-killed 3-star buck is worth more than its hide alone.
                const int whole = sim.hunting().carcassValue(*x);
                const int hide = species(SpeciesId::Whitetail).peltValue;
                check(whole > hide, "a whole fresh carcass sells for more than the hide", whole);
                Animal* y = sim.wildlife().find(buck);
                y->grade = 1;
                const int poor = sim.hunting().carcassValue(*y);
                check(poor < whole, "a 1-star buck fetches less", poor);
                y->grade = 3;
                y->decay = 80.0f;
                check(sim.hunting().carcassValue(*y) < poor, "and a rotten one less again", sim.hunting().carcassValue(*y));
            }
        }

        // Field dressing: hold E on a fresh doe guts it first, then a second hold skins it.
        {
            sim.wildlife().clear();
            sim.dropPlayerAt(sim.player().feet().x, sim.player().feet().z, sim.player().yaw());
            run(sim, idle, 1.5f);
            const glm::vec3 f1 = sim.player().feet();
            const float y1 = sim.player().yaw();
            const glm::vec2 fw1(std::sin(y1), std::cos(y1));
            const uint32_t doe = sim.wildlife().spawnCarcass(*world, SpeciesId::Whitetail, flat(f1) + fw1 * 1.5f, y1, 0.5f, 0.0f, false);
            const uint32_t other = sim.wildlife().spawnCarcass(*world, SpeciesId::Whitetail, flat(f1) - fw1 * 6.0f, y1, 0.5f, 0.0f, false);
            Animal* d = sim.wildlife().find(doe);
            Animal* o = sim.wildlife().find(other);
            check(d && o, "two fresh does", d && o ? 1.0 : 0.0);
            if (d && o) {
                d->killedByPlayer = o->killedByPlayer = true;
                run(sim, idle, 0.3f);
                const float kgBefore = sim.wildlife().carcassKg(*d);
                const int valueBefore = sim.hunting().carcassValue(*d);
                std::printf("    prompt: %s\n", sim.hunting().prompt().c_str());
                check(sim.hunting().prompt().find("field dress") != std::string::npos, "the prompt offers to field dress it", 0.0);
                SimInput hold;
                hold.hunting.interactHeld = true;
                hold.hunting.interact = true;
                sim.update(hold, Simulation::kStep);
                hold.hunting.interact = false;
                run(sim, hold, 5.5f);
                d = sim.wildlife().find(doe);
                check(d && d->dressed && !d->skinned, "holding E field dresses it (and doesn't skin it in the same press)",
                      d ? double(d->dressed) + 2.0 * double(d->skinned) : -1.0);
                if (d) {
                    const float kgAfter = sim.wildlife().carcassKg(*d);
                    std::printf("    %.0f kg -> %.0f kg dressed, worth $%d -> $%d\n", double(kgBefore), double(kgAfter), valueBefore,
                                sim.hunting().carcassValue(*d));
                    check(kgAfter < kgBefore * 0.8f, "lighter once dressed", kgAfter);
                    check(sim.hunting().carcassValue(*d) > valueBefore, "and worth more whole", sim.hunting().carcassValue(*d));
                    const float d0 = d->decay, o0 = o->decay;
                    run(sim, idle, 30.0f);
                    d = sim.wildlife().find(doe);
                    o = sim.wildlife().find(other);
                    if (d && o) {
                        std::printf("    in 30 s it aged %.3f game h, the undressed one %.3f\n", double(d->decay - d0), double(o->decay - o0));
                        check(d->decay - d0 < (o->decay - o0) * 0.7f, "a dressed carcass keeps longer", d->decay - d0);
                    }
                    const size_t pelts = sim.hunting().pelts().size();
                    sim.update(hold, Simulation::kStep);
                    run(sim, hold, 4.5f);
                    run(sim, idle, 0.2f);
                    check(sim.hunting().pelts().size() == pelts + 1, "a second hold skins it", double(sim.hunting().pelts().size()));
                }
            }
        }
        sim.wildlife().clear();
        run(sim, idle, 1.0f);
    }
    std::printf("Fish and fishing (W8):\n");
    {
        using namespace wildlife;
        // Real length-weight curves.
        const float lmb = fishWeightKg(FishKind::LargemouthBass, 50.0f), musky = fishWeightKg(FishKind::Muskellunge, 120.0f);
        const float gill = fishWeightKg(FishKind::Bluegill, 20.0f), eye = fishWeightKg(FishKind::Walleye, 60.0f);
        std::printf("    50 cm largemouth %.2f kg, 120 cm muskie %.1f kg, 20 cm bluegill %.2f kg, 60 cm walleye %.2f kg\n", double(lmb),
                    double(musky), double(gill), double(eye));
        check(lmb > 1.6f && lmb < 2.6f && musky > 9.0f && musky < 15.0f && gill > 0.14f && gill < 0.32f && eye > 1.7f && eye < 2.8f,
              "fish weigh what real ones do at their length", lmb);
        check(waterTempC(WaterLake, 40.0f) < 5.0f && waterTempC(WaterLake, 225.0f) > 18.0f, "the lake is cold in February, warm in August",
              waterTempC(WaterLake, 225.0f));
        check(feedingChance(FishKind::Walleye, 23.0f, 18.0f, LureJig) > feedingChance(FishKind::Walleye, 13.0f, 18.0f, LureJig) &&
                  feedingChance(FishKind::ChannelCatfish, 23.0f, 26.0f, LureSpinner) == 0.0f,
              "walleye feed at night, catfish ignore a spinner", feedingChance(FishKind::Walleye, 23.0f, 18.0f, LureJig));

        // A shore with deep enough water in front: the lake, or a tarn.
        glm::vec2 shore(0.0f), out(0.0f);
        bool found = false;
        const glm::vec2 from(sim.player().feet().x, sim.player().feet().z);
        for (int ring = 1; ring < 400 && !found; ++ring) {
            for (int k = 0; k < 24 && !found; ++k) {
                const float a = float(k) / 24.0f * 6.2831853f;
                const glm::vec2 p = from + glm::vec2(std::sin(a), std::cos(a)) * (float(ring) * 40.0f);
                if (watersAt(*world, p) != WaterNone || world->groundHeight(p) > 12.0f)
                    continue;
                for (int j = 0; j < 16 && !found; ++j) {
                    const float b = float(j) / 16.0f * 6.2831853f;
                    const glm::vec2 dir(std::sin(b), std::cos(b));
                    bool wet = true;
                    for (float d = 4.0f; d <= 18.0f && wet; d += 1.5f)
                        wet = waterDepth(*world, p + dir * d) > (d < 9.0f ? 0.3f : 1.0f);
                    if (wet && watersAt(*world, p + dir * 1.0f) == WaterNone) {
                        shore = p;
                        out = dir;
                        found = true;
                    }
                }
            }
        }
        check(found, "found a shore with deep water in front", found ? 1.0 : 0.0);
        if (found) {
            std::printf("    fishing from (%.0f, %.0f), water kind %d, %.1f m deep 10 m out\n", double(shore.x), double(shore.y),
                        int(watersAt(*world, shore + out * 10.0f)), double(waterDepth(*world, shore + out * 10.0f)));
            sim.wildlife().clear();
            sim.dropPlayerAt(shore.x, shore.y, std::atan2(out.x, out.y));
            run(sim, idle, 1.0f);
            hunting::Fishing& rod = sim.hunting().fishing();
            rod.owned = true;
            const glm::vec3 look = glm::normalize(glm::vec3(out.x, -0.05f, out.y));
            SimInput f;
            f.cameraYaw = std::atan2(out.x, -out.y);
            f.combat.cameraDir = look;
            f.combat.cameraPos = sim.player().focus();
            SimInput e = f;
            e.hunting.interact = e.hunting.interactHeld = true;
            sim.update(e, Simulation::kStep);
            run(sim, f, 0.5f);
            check(rod.state() == hunting::RodState::Ready, "E by the water gets the rod out", double(rod.state()));
            const float tipUp = rod.tip().y - sim.player().feet().y;
            check(tipUp > 1.2f && glm::distance(rod.tip(), rod.butt()) > 1.8f, "the rod stands up out of his hands", tipUp);
            // Cast a spinner.
            SimInput load = f;
            load.hunting.fishing.castHeld = true;
            run(sim, load, 0.9f);
            run(sim, f, 4.0f);
            const float castLen = glm::length(glm::vec2(rod.lurePosition().x - shore.x, rod.lurePosition().z - shore.y));
            std::printf("    cast %.1f m, state %d\n", double(castLen), int(rod.state()));
            check(rod.state() == hunting::RodState::Fishing && castLen > 8.0f, "a cast lands out in the water", castLen);
            // A hungry trout or bass right by the lure: work it in until one takes it, set the hook, play it, land it.
            bool hooked = false, landed = false, lostOne = false;
            float fightTime = 0.0f;
            for (int attempt = 0; attempt < 8 && !landed; ++attempt) {
                if (rod.state() == hunting::RodState::Ready) {
                    run(sim, load, 0.8f);
                    run(sim, f, 3.5f);
                }
                if (rod.state() != hunting::RodState::Fishing)
                    continue;
                const glm::vec3 lp = rod.lurePosition();
                const uint32_t id = sim.wildlife().fishes().spawn(*world, FishKind::LargemouthBass, lp + glm::vec3(out.x, 0.0f, out.y) * 1.2f, 42.0f);
                (void)id;
                for (int i = 0; i < 60 * 60 && !hooked && rod.state() == hunting::RodState::Fishing; ++i) {
                    SimInput step = f;
                    step.hunting.fishing.castHeld = (i / 20) % 3 != 0; // reel, pause, reel
                    if (sim.hunting().prompt().find("Lift the rod") != std::string::npos)
                        step.hunting.fishing.rodUpPressed = step.hunting.fishing.rodUpHeld = true;
                    sim.update(step, Simulation::kStep);
                    hooked = rod.state() == hunting::RodState::Hooked;
                }
                if (!hooked)
                    continue;
                // The fight: rod up, reel when it isn't taking drag.
                for (int i = 0; i < 60 * 240 && rod.state() == hunting::RodState::Hooked; ++i) {
                    SimInput step = f;
                    step.hunting.fishing.rodUpHeld = true;
                    step.hunting.fishing.castHeld = !rod.dragSinging();
                    if (sim.hunting().prompt().find("land it") != std::string::npos) {
                        step.hunting.interact = step.hunting.interactHeld = true;
                        landed = true;
                    }
                    sim.update(step, Simulation::kStep);
                    fightTime += Simulation::kStep;
                }
                if (!landed) {
                    lostOne = true;
                    hooked = false;
                }
            }
            std::printf("    hooked %d, landed %d after a %.0f s fight (lost one first: %d), lost %d\n", int(hooked), int(landed),
                        double(fightTime), int(lostOne), rod.lost);
            check(hooked, "a fish took the lure and the hook was set", hooked ? 1.0 : 0.0);
            check(landed && rod.state() == hunting::RodState::Holding, "played it out and landed it", double(rod.state()));
            if (rod.held()) {
                std::printf("    landed: %s\n", sim.hunting().prompt().c_str());
                const size_t before = rod.creel.size();
                run(sim, e, Simulation::kStep);
                run(sim, f, 0.3f);
                check(rod.creel.size() == before + 1 && rod.state() == hunting::RodState::Ready, "kept it in the creel",
                      double(rod.creel.size()));
                check(rod.creelValue() > 0, "and Earl will pay for it", rod.creelValue());
            }
            sim.update(e, Simulation::kStep);
            run(sim, f, 0.3f);
            check(rod.state() == hunting::RodState::Away, "E again puts the rod away", double(rod.state()));

            // A frog on the bank leaps in as you come up; a basking turtle slides off long before.
            {
                FishSystem& fs = sim.wildlife().fishes();
                const glm::vec2 side(out.y, -out.x);
                const uint32_t frog = fs.spawnHerp(*world, HerpKind::GreenFrog, shore + side * 6.0f, out);
                const uint32_t turtle = fs.spawnHerp(*world, HerpKind::PaintedTurtle, shore - side * 25.0f, out);
                sim.dropPlayerAt(shore.x + side.x * 14.0f - out.x * 2.0f, shore.y + side.y * 14.0f - out.y * 2.0f, 0.0f);
                run(sim, idle, 0.5f);
                auto herp = [&](uint32_t id) -> const Herp* {
                    for (const Herp& h : fs.herps())
                        if (h.id == id)
                            return &h;
                    return nullptr;
                };
                check(herp(frog) && herp(frog)->state == HerpState::Sit, "a green frog sits on the bank", herp(frog) ? double(herp(frog)->state) : -1.0);
                SimInput walk2;
                walk2.move = {0.0f, 1.0f};
                const glm::vec2 to = glm::normalize((shore + side * 6.0f) - glm::vec2(sim.player().feet().x, sim.player().feet().z));
                walk2.cameraYaw = std::atan2(to.x, -to.y);
                int plops = 0;
                bool turtleSlid = false;
                for (int i = 0; i < 60 * 8; ++i) {
                    sim.update(walk2, Simulation::kStep);
                    plops += int(fs.takePlops().size());
                    if (const Herp* t = herp(turtle))
                        turtleSlid = turtleSlid || t->state != HerpState::Bask;
                    const Herp* h = herp(frog);
                    if (h && (h->state == HerpState::Swim || h->state == HerpState::Float))
                        break;
                }
                const Herp* h = herp(frog);
                std::printf("    frog %s, %d plop(s), turtle slid in: %d\n", h ? (h->state == HerpState::Swim ? "swimming" : "elsewhere") : "gone", plops,
                            int(turtleSlid));
                check(h && (h->state == HerpState::Swim || h->state == HerpState::Float) && plops > 0, "it leapt into the water with a plop",
                      double(plops));
            }
        }
        sim.wildlife().clear();
    }
    std::printf("Birds up close (W9):\n");
    {
        using namespace wildlife;
        WildlifeSystem& w = sim.wildlife();
        sim.dropPlayerAt(meadow->position.x, meadow->position.y, 0.0f);
        run(sim, idle, 0.3f);
        w.clear();
        w.autoSpawn = false;
        const int flocksWere = w.maxFlocks;
        w.maxFlocks = 0; // only the birds put down here
        WildlifeInputs in;
        in.player = sim.player().feet();
        in.hour = 9.0f, in.dayOfYear = 200.0f, in.airC = 22.0f;
        const glm::vec2 here = flat(in.player);
        auto birdsOf = [&](BirdKind k) {
            std::vector<const Bird*> v;
            for (const Bird& b : w.birds())
                if (b.kind == k && !b.dead)
                    v.push_back(&b);
            return v;
        };
        // Crows down in the grass 80 m off: wings folded, sitting up a little, heads going, pecking.
        w.spawnFlock(*world, BirdKind::Crow, here + glm::vec2(80.0f, 0.0f), 5, true);
        float maxPeck = 0.0f, maxTurn = 0.0f;
        int samples = 0, folded = 0;
        for (int i = 0; i < 20 * 60; ++i) {
            w.step(*world, in, Simulation::kStep);
            for (const Bird* b : birdsOf(BirdKind::Crow))
                if (b->landed) {
                    maxPeck = std::max(maxPeck, b->peck);
                    maxTurn = std::max(maxTurn, std::abs(b->headYaw));
                    if (i > 60) {
                        ++samples; // (a wing-stretch now and then opens them)
                        folded += b->fold > 0.95f ? 1 : 0;
                    }
                }
        }
        const float foldedShare = samples > 0 ? float(folded) / float(samples) : 0.0f;
        std::printf("    crows: wings folded %.0f%% of the time, head turned up to %.2f rad, pecked down to %.2f\n", double(foldedShare * 100.0f),
                    double(maxTurn), double(maxPeck));
        check(foldedShare > 0.85f, "landed crows keep their wings folded", foldedShare);
        check(maxTurn > 0.3f, "they look about", maxTurn);
        check(maxPeck > 0.6f, "and peck at the ground", maxPeck);
        // Walk up on them: they burst off, wings open.
        in.player = glm::vec3(here.x + 70.0f, world->groundHeight(here + glm::vec2(70.0f, 0.0f)), here.y);
        float burst = 0.0f, foldAfter = 1.0f;
        bool flew = false;
        for (int i = 0; i < 3 * 60; ++i) {
            w.step(*world, in, Simulation::kStep);
            for (const Bird* b : birdsOf(BirdKind::Crow)) {
                burst = std::max(burst, b->burst);
                if (!b->landed) {
                    flew = true;
                    if (i > 60)
                        foldAfter = std::min(foldAfter, b->fold);
                }
            }
        }
        check(flew && burst > 0.5f && foldAfter < 0.1f, "close in and they burst up, wings spread", burst);
        w.clear();

        // Sandhill cranes flying in to land: they flare, then fold up on the ground.
        float flare = 0.0f;
        bool down = false;
        for (int attempt = 0; attempt < 4 && !down; ++attempt) { // (where a flock chooses to come down is up to it)
            w.clear();
            w.spawnFlock(*world, BirdKind::Crane, here + glm::vec2(-60.0f, 40.0f), 3, false);
            for (int i = 0; i < 180 * 60 && !down; ++i) {
                w.step(*world, in, Simulation::kStep);
                for (const Bird* b : birdsOf(BirdKind::Crane)) {
                    flare = std::max(flare, b->flare);
                    down = down || (b->landed && flare > 0.5f);
                }
            }
        }
        check(flare > 0.5f && down, "cranes flare to land and come down", flare);
        w.clear();

        // Mallards on open water: they swim, riding on the surface.
        glm::vec2 shore(0.0f), out(0.0f);
        if (findShore(*world, here, shore, out)) {
            const glm::vec2 pond = shore + out * 10.0f;
            in.player = glm::vec3(shore.x - out.x * 60.0f, world->groundHeight(shore - out * 60.0f), shore.y - out.y * 60.0f);
            w.spawnFlock(*world, BirdKind::Mallard, pond, 4, true);
            for (int i = 0; i < 10 * 60; ++i)
                w.step(*world, in, Simulation::kStep);
            int swimming = 0, afloat = 0;
            for (const Bird* b : birdsOf(BirdKind::Mallard)) {
                swimming += b->swimming ? 1 : 0;
                float surface = 0.0f;
                if (b->swimming && watersAt(*world, flat(b->position), &surface) != WaterNone && std::abs(b->position.y - surface) < 0.05f)
                    ++afloat;
            }
            std::printf("    mallards: %d swimming, %d riding the surface\n", swimming, afloat);
            check(swimming >= 2 && afloat == swimming, "mallards swim on open water", double(swimming));
            w.clear();
            // A loon goes under for fish, and comes up somewhere else.
            const glm::vec2 deep = shore + out * 18.0f;
            w.spawnFlock(*world, BirdKind::Loon, deep, 1, true);
            bool under = false, upAgain = false;
            for (int i = 0; i < 240 * 60 && !upAgain; ++i) {
                w.step(*world, in, Simulation::kStep);
                for (const Bird* b : birdsOf(BirdKind::Loon)) {
                    under = under || b->underwater > 0.0f;
                    upAgain = upAgain || (under && b->underwater <= 0.0f && b->swimming);
                }
            }
            check(under && upAgain, "a loon dives under and surfaces again", under ? 1.0 : 0.0);
            w.clear();
            // An osprey over the water: it hovers, stoops, hits the water and (mostly) flies off with a fish.
            int plunges = 0, fish = 0;
            for (int attempt = 0; attempt < 12 && fish == 0; ++attempt) {
                w.clear();
                w.spawnFlock(*world, BirdKind::Osprey, deep + glm::vec2(float(attempt % 3) * 7.0f, float(attempt / 3) * 5.0f), 1, false);
                for (int skip = 0; skip < attempt * 17; ++skip) // (a different draw each try, should clear() reseed)
                    w.step(*world, in, Simulation::kStep);
                int lastDive = 0;
                for (int i = 0; i < 240 * 60 && fish == 0; ++i) {
                    w.step(*world, in, Simulation::kStep);
                    for (const Bird* b : birdsOf(BirdKind::Osprey)) {
                        if (b->dive == 3 && lastDive != 3)
                            ++plunges;
                        lastDive = b->dive;
                        fish += b->prey > 0.0f && b->preyInFeet ? 1 : 0;
                    }
                }
            }
            std::printf("    osprey: %d plunge(s), fish in its talons: %d\n", plunges, int(fish > 0));
            check(plunges > 0 && fish > 0, "an osprey plunges and carries off a fish", double(plunges));
        } else {
            check(false, "found water for the mallards", 0.0);
        }
        w.clear();
        w.maxFlocks = flocksWere;
        w.autoSpawn = true;
    }
    std::printf(g_failures == 0 ? "\nAll wildlife checks passed\n" : "\n%d wildlife check(s) FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
