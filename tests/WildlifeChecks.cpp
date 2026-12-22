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

    // The fireman's carry: tap E to shoulder it, walk heavy, E to put it down.
    if (deer) {
        std::printf("Fireman's carry:\n");
        SimInput tap;
        tap.hunting.interact = tap.hunting.interactHeld = true;
        sim.update(tap, Simulation::kStep);
        tap.hunting.interact = false;
        for (int i = 0; i < 5; ++i)
            sim.update(tap, Simulation::kStep);
        run(sim, idle, 1.6f); // heaved up and settled
        check(deer->carried && sim.player().carryBlend() > 0.9f, "tapped E: the deer goes up over his shoulders", deer->carried ? 1 : 0);
        using namespace redline::physics;
        const auto& tb = sim.player().bones();
        const glm::vec3 f = sim.player().feet();
        const float over = deer->bones[wildlife::Chest].position.y - f.y;
        check(over > 1.25f && over < 2.1f, "its body rides at shoulder height (m above his feet)", over);
        const glm::vec3 handL = tb[ForeArmL].position + tb[ForeArmL].rotation * glm::vec3(0.0f, -sim.player().rig().boneLength(ForeArmL), 0.0f);
        const glm::vec3 handR = tb[ForeArmR].position + tb[ForeArmR].rotation * glm::vec3(0.0f, -sim.player().rig().boneLength(ForeArmR), 0.0f);
        const float frontGap = std::min(glm::distance(deer->bones[wildlife::FrontLowerL].position, handL),
                                        glm::distance(deer->bones[wildlife::FrontFootL].position, handL));
        const float hindGap = std::min(glm::distance(deer->bones[wildlife::HindLowerR].position, handR),
                                       glm::distance(deer->bones[wildlife::HindFootR].position, handR));
        check(frontGap < 0.3f && hindGap < 0.3f, "front legs in his left hand, hind legs in his right (worst gap, m)",
              std::max(frontGap, hindGap));
        check(deer->bones[wildlife::Head].position.y < deer->bones[wildlife::Chest].position.y - 0.2f,
              "its head hangs down his side", deer->bones[wildlife::Chest].position.y - deer->bones[wildlife::Head].position.y);
        // Walking under it: slower, no sprint, and it rocks with his steps.
        SimInput walk;
        walk.move = {0.0f, 1.0f};
        walk.sprint = true;
        walk.cameraYaw = 0.0f;
        const glm::vec3 from = sim.player().feet();
        float swayMin = 1.0f, swayMax = -1.0f, headMin = 99.0f, headMax = -99.0f;
        bool nanFree = true;
        for (int i = 0; i < 3 * 60; ++i) {
            sim.update(walk, Simulation::kStep);
            const motion::CarryFrame cf = sim.player().carryFrame();
            swayMin = std::min(swayMin, cf.sway.x);
            swayMax = std::max(swayMax, cf.sway.x);
            const float hy = deer->bones[wildlife::Head].position.y - sim.player().feet().y;
            headMin = std::min(headMin, hy);
            headMax = std::max(headMax, hy);
            nanFree = nanFree && !std::isnan(deer->bones[wildlife::Head].position.x);
        }
        const float pace = glm::length(flat(sim.player().feet()) - flat(from)) / 3.0f;
        check(pace > 0.6f && pace < 2.1f, "walks heavy under it: a walk, not a jog or a sprint (m/s)", pace);
        check(swayMax - swayMin > 0.01f && headMax - headMin > 0.03f, "it rocks on his shoulders, its head swinging (m)", headMax - headMin);
        check(nanFree, "carried bones stay finite", nanFree ? 1 : 0);
        // Put it down.
        SimInput put;
        put.hunting.interact = put.hunting.interactHeld = true;
        sim.update(put, Simulation::kStep);
        put.hunting.interact = false;
        for (int i = 0; i < 10; ++i)
            sim.update(put, Simulation::kStep);
        run(sim, idle, 4.0f);
        const float lies = deer->bones[wildlife::Chest].position.y - sim.player().feet().y;
        check(!deer->carried && lies < 0.8f, "E: shrugged off, it lands on the ground (chest m above his feet)", lies);
        check(sim.hunting().pelts().empty(), "and it wasn't skinned by the same press", double(sim.hunting().pelts().size()));
        const glm::vec3 c = deer->bones[wildlife::Chest].position;
        sim.dropPlayerAt(c.x + 1.2f, c.z, 0.0f);
        run(sim, idle, 1.0f);
    }
    SimInput skin;
    skin.hunting.interactHeld = true;
    run(sim, skin, 5.0f);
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
        sim.wildlife().spawnGroup(*world, SpeciesId::Tiger, flat(f0) + fw * 35.0f, 1);
        bool hunted = false, attacked = false;
        for (int i = 0; i < 25 * 60 && !attacked; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const auto& a : sim.wildlife().animals())
                if (a->species == SpeciesId::Tiger) {
                    hunted = hunted || ((a->state == AnimalState::Stalk || a->state == AnimalState::Chase) && a->targetPlayer);
                    attacked = attacked || a->state == AnimalState::Attack;
                }
        }
        check(hunted, "it came for you", hunted ? 1.0 : 0.0);
        check(attacked, "and attacked", attacked ? 1.0 : 0.0);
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

    std::printf(g_failures == 0 ? "\nAll wildlife checks passed\n" : "\n%d wildlife check(s) FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
