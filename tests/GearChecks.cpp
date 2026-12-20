// Headless checks of Teo's equipment (game/src/gear/):
//
//   * the catalogue: every item has a key, a model node, a real weight and price;
//   * the kit: owning, picking off the wheel (hand tools vs worn things), batteries
//     and consumables running down, saving and loading every line back;
//   * using it: binoculars raise to the eye and range and tag what's in the reticle,
//     the camera zooms and takes photos, the flashlight clicks, strobes and dies with
//     its battery, the lighter burns its fuel, first aid takes four seconds and heals,
//     headphones hush the world, a mask goes on and changes the description;
//   * the arms: every hold puts the tool's grip in the right palm, in front of him;
//   * the models: the Blender kit has every item and mask, at a believable size.
//
// Run RedlineGearChecks; it returns non-zero if any check failed.

#include "gear/Entry.h"
#include "gear/Gear.h"
#include "gear/GearKit.h"
#include "gear/GearPose.h"
#include "gear/GearProps.h"
#include "gear/GearSystem.h"

#include <redline/Textures.h>
#include <redline/physics/Humanoid.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>
#include <cstdio>
#include <string>
#include <unordered_map>

using namespace sandbox::gear;

namespace {

int g_failed = 0;

void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_failed;
}

GearWorld quietWorld()
{
    GearWorld w;
    w.eye = {0.0f, 1.7f, 0.0f};
    w.viewPos = {0.0f, 1.7f, 0.0f};
    w.viewDir = {0.0f, 0.0f, 1.0f};
    return w;
}

void run(GearSystem& g, GearWorld& w, const GearInput& in, float seconds, float dt = 1.0f / 60.0f)
{
    for (float t = 0.0f; t < seconds; t += dt) {
        w.time += dt;
        g.step(in, w, dt);
    }
}

bool heard(const GearSystem& g, GearSound s)
{
    for (const GearEvent& e : g.events())
        if (e.sound == s)
            return true;
    return false;
}

void catalogue()
{
    std::unordered_map<std::string, int> keys;
    bool allGood = true;
    for (int i = 0; i < kGearCount; ++i) {
        const GearInfo& g = gearInfo(GearId(i));
        allGood &= g.id == GearId(i) && g.key && *g.key && g.node && *g.node && g.weightKg > 0.0f && g.price > 0 && g.icon == i;
        ++keys[g.key];
        allGood &= gearByKey(g.key) == GearId(i);
    }
    check(allGood, "catalogue: every item has its id, key, node, weight, price and a stable icon");
    check(int(keys.size()) == kGearCount, "catalogue: keys are unique");
    check(gearByKey("nonsense") == GearId::Count, "catalogue: unknown key -> Count");
    // The ones vvslov asked for are all there.
    const char* asked[] = {"binoculars", "flashlight", "duffel", "headphones", "prybar", "mask", "metaldetector", "slimjim",
                           "snapgun", "cutoff", "keycloner", "jammer", "camera", "fishingrod"};
    bool all = true;
    for (const char* k : asked)
        all &= gearByKey(k) != GearId::Count;
    check(all, "catalogue: the 14 asked-for items exist");
    check(gearInfo(GearId::SnapGun).noiseMetres < gearInfo(GearId::PryBar).noiseMetres &&
              gearInfo(GearId::PryBar).noiseMetres < gearInfo(GearId::CutOffTool).noiseMetres,
          "catalogue: snap gun quieter than a pry bar, quieter than a cut-off wheel");
}

void kit()
{
    GearKit k;
    check(!k.owns(GearId::Binoculars) && !k.select(GearId::Binoculars), "kit: can't pick what you don't own");
    k.give(GearId::Binoculars);
    k.give(GearId::Duffel);
    k.give(GearId::ZipTies);
    check(k.select(GearId::Binoculars) && k.held() == GearId::Binoculars, "kit: a hand tool goes into his hands");
    check(k.select(GearId::Binoculars) && k.held() == GearId::Count, "kit: picking it again puts it away");
    check(k.equip(GearId::Duffel) && k.worn(GearId::Duffel) && k.held() == GearId::Count, "kit: the duffel is worn, hands stay free");
    check(k.state(GearId::ZipTies).count == gearInfo(GearId::ZipTies).startCount && k.useCount(GearId::ZipTies),
          "kit: consumables come with their count and get used");
    k.drain(GearId::Binoculars, gearInfo(GearId::Binoculars).runtimeSeconds * 0.5f);
    check(std::abs(k.state(GearId::Binoculars).charge - 0.5f) < 0.01f, "kit: half the runtime = half the battery");
    k.drain(GearId::Binoculars, gearInfo(GearId::Binoculars).runtimeSeconds);
    check(!k.usable(GearId::Binoculars), "kit: a flat battery isn't usable");
    k.recharge(GearId::Binoculars);
    check(k.usable(GearId::Binoculars), "kit: recharged");
    k.giveMask(MaskKind::Clown);
    k.setMask(MaskKind::Clown);
    k.give(GearId::Mask);
    k.setWorn(GearId::Mask, true);
    const std::vector<WheelEntry> wheel = k.wheelEntries();
    bool wheelOk = int(wheel.size()) == kGearCount;
    for (int i = 0; i < int(wheel.size()); ++i)
        wheelOk &= wheel[size_t(i)].icon == i && !wheel[size_t(i)].category.empty() && !wheel[size_t(i)].name.empty();
    check(wheelOk, "kit: wheel entries, one per item, with category and stable icon");
    check(wheel[size_t(GearId::Duffel)].active && wheel[size_t(GearId::Mask)].name == maskInfo(MaskKind::Clown).name,
          "kit: wheel shows what's worn and which mask");

    // Save and load: everything comes back.
    k.select(GearId::Binoculars);
    k.drain(GearId::Binoculars, 1000.0f);
    k.wear(GearId::Duffel, 0.25f);
    GearKit back;
    for (const std::string& line : k.save())
        check(back.load(line), "kit: loads its own line: " + line.substr(0, 40));
    check(!back.load("body cores 1 2 3"), "kit: other lines aren't ours");
    bool same = back.held() == k.held() && back.mask() == k.mask() && back.ownsMask(MaskKind::Clown) && back.masked();
    for (int i = 0; i < kGearCount; ++i) {
        const GearState& a = k.state(GearId(i));
        const GearState& b = back.state(GearId(i));
        same &= a.owned == b.owned && std::abs(a.condition - b.condition) < 1e-3f && std::abs(a.charge - b.charge) < 1e-3f &&
                a.count == b.count && k.worn(GearId(i)) == back.worn(GearId(i));
    }
    check(same, "kit: save -> load round trip keeps everything");
    GearKit all;
    all.giveAll();
    check(all.carriedKg() > 20.0f && all.duffelLitresUsed() > 0.0f, "kit: the whole kit is heavy (" + std::to_string(all.carriedKg()) + " kg)");
}

void binoculars()
{
    GearSystem g;
    g.kit().give(GearId::Binoculars);
    GearWorld w = quietWorld();
    w.rayDistance = [](const glm::vec3&, const glm::vec3&, float) { return 243.0f; };
    w.targets = [] {
        return std::vector<GearWorld::Target>{{7u, 0, {0.5f, 1.7f, 200.0f}, "Person"}, {9u, 1, {60.0f, 1.0f, 200.0f}, "Car"}};
    };
    glm::vec3 personAt{0.5f, 1.7f, 200.0f};
    w.locate = [&](uint32_t id, int, glm::vec3& at) {
        if (id != 7u)
            return false;
        at = personAt;
        return true;
    };
    GearInput pick;
    pick.pick = int(GearId::Binoculars);
    run(g, w, pick, 1.0f / 60.0f);
    check(g.kit().held() == GearId::Binoculars, "binoculars: in hand from the wheel");
    GearInput aim;
    aim.aim = true;
    run(g, w, aim, 0.1f);
    check(!g.lookingThrough(), "binoculars: not at the eye at once");
    run(g, w, aim, 0.6f);
    check(g.lookingThrough() && std::abs(g.opticFov() - 3.7f) < 0.5f, "binoculars: at the eye in ~0.35 s, 10x field of view");
    check(std::abs(g.range() - 243.0f) < 0.5f, "binoculars: rangefinder reads the distance");
    check(g.inReticle() && g.inReticle()->id == 7u, "binoculars: the person in the reticle (not the car 17 degrees off)");
    GearInput tag = aim;
    tag.usePressed = tag.use = true;
    g.step(tag, w, 1.0f / 60.0f);
    check(g.tags().size() == 1 && heard(g, GearSound::RangeBeep), "binoculars: LMB tags them, with a beep");
    personAt = {30.0f, 0.0f, 150.0f};
    run(g, w, GearInput{}, 1.0f);
    check(!g.tags().empty() && glm::length(g.tags()[0].lastSeen - personAt) < 0.01f, "binoculars: the tag follows them");
    run(g, w, GearInput{}, 130.0f, 0.5f);
    check(g.tags().empty(), "binoculars: tags run out after two minutes");
}

void camera()
{
    GearSystem g;
    g.kit().give(GearId::Camera);
    GearWorld w = quietWorld();
    GearInput in;
    in.pick = int(GearId::Camera);
    run(g, w, in, 1.0f / 60.0f);
    in = {};
    in.aim = true;
    run(g, w, in, 0.6f);
    const float wide = g.opticFov();
    in.zoom = 6.0f;
    g.step(in, w, 1.0f / 60.0f);
    check(g.focalLength() > 70.0f && g.opticFov() < wide && heard(g, GearSound::ZoomStep), "camera: the wheel zooms in (narrower view)");
    in.zoom = 0.0f;
    in.usePressed = in.use = true;
    g.step(in, w, 1.0f / 60.0f);
    check(g.takePhoto() && g.shots() == 1 && heard(g, GearSound::Shutter), "camera: LMB takes a photo");
    g.step(in, w, 1.0f / 60.0f);
    check(!g.takePhoto(), "camera: the shutter has to recover (no 60 photos a second)");
}

void flashlight()
{
    GearSystem g;
    g.kit().give(GearId::Flashlight);
    GearWorld w = quietWorld();
    GearInput in;
    in.pick = int(GearId::Flashlight);
    run(g, w, in, 1.0f / 60.0f);
    GearInput click;
    click.usePressed = click.use = true;
    g.step(click, w, 1.0f / 60.0f);
    check(g.lightOn() && !g.strobing() && heard(g, GearSound::ClickOn), "flashlight: a click turns it on");
    run(g, w, GearInput{}, 1.0f);
    g.step(click, w, 1.0f / 60.0f);
    check(!g.lightOn(), "flashlight: another click turns it off");
    run(g, w, GearInput{}, 1.0f);
    g.step(click, w, 1.0f / 60.0f);
    run(g, w, GearInput{}, 0.15f);
    g.step(click, w, 1.0f / 60.0f);
    check(g.lightOn() && g.strobing(), "flashlight: a quick double click strobes");
    int changes = 0;
    bool lit = g.lightLit();
    for (int i = 0; i < 60; ++i) {
        g.step(GearInput{}, w, 1.0f / 60.0f);
        changes += g.lightLit() != lit;
        lit = g.lightLit();
    }
    check(changes >= 18 && changes <= 30, "flashlight: strobes ~12 Hz (" + std::to_string(changes) + " changes a second)");
    g.kit().drain(GearId::Flashlight, gearInfo(GearId::Flashlight).runtimeSeconds);
    g.step(GearInput{}, w, 1.0f / 60.0f);
    check(!g.lightOn(), "flashlight: goes out when the battery dies");
    g.step(click, w, 1.0f / 60.0f);
    check(!g.lightOn() && heard(g, GearSound::Empty), "flashlight: a dead one just clicks");
}

void lighterAndFirstAid()
{
    GearSystem g;
    g.kit().give(GearId::Lighter);
    g.kit().give(GearId::FirstAid);
    GearWorld w = quietWorld();
    float health = 50.0f;
    w.heal = [&](float a) {
        if (health >= 100.0f)
            return false;
        health = std::min(100.0f, health + a);
        return true;
    };
    GearInput in;
    in.pick = int(GearId::Lighter);
    run(g, w, in, 1.0f / 60.0f);
    GearInput click;
    click.usePressed = click.use = true;
    g.step(click, w, 1.0f / 60.0f);
    check(g.flame() && heard(g, GearSound::LighterOpen), "lighter: flips open and lights");
    const float fuel = g.kit().state(GearId::Lighter).charge;
    run(g, w, GearInput{}, 60.0f, 0.1f);
    check(g.kit().state(GearId::Lighter).charge < fuel, "lighter: burns its fuel");
    w.underwater = true;
    g.step(GearInput{}, w, 1.0f / 60.0f);
    check(!g.flame(), "lighter: goes out under water");
    w.underwater = false;

    in.pick = int(GearId::FirstAid);
    run(g, w, in, 1.0f / 60.0f);
    const int kits = g.kit().state(GearId::FirstAid).count;
    GearInput hold;
    hold.use = true;
    run(g, w, hold, 2.0f);
    check(g.treating() > 0.4f && g.treating() < 0.6f && health == 50.0f, "first aid: half way after 2 s, no healing yet");
    run(g, w, GearInput{}, 0.1f);
    check(g.treating() < 0.0f, "first aid: letting go stops it");
    run(g, w, hold, 4.05f);
    check(health > 80.0f && g.kit().state(GearId::FirstAid).count == kits - 1, "first aid: 4 s heals 35 and uses one");
}

void worn()
{
    GearSystem g;
    g.kit().give(GearId::Headphones);
    g.kit().give(GearId::Mask);
    g.kit().giveMask(MaskKind::Balaclava);
    g.kit().giveMask(MaskKind::Hockey);
    g.kit().setMask(MaskKind::Balaclava);
    GearWorld w = quietWorld();
    GearInput in;
    in.pick = int(GearId::Headphones);
    run(g, w, in, 1.0f / 60.0f);
    check(heard(g, GearSound::HeadphonesOn), "headphones: on, with the sound of it");
    run(g, w, GearInput{}, 2.0f);
    check(g.hush() > 0.8f, "headphones: the world goes quiet");
    g.kit().drain(GearId::Headphones, 1e9f);
    run(g, w, GearInput{}, 2.0f);
    check(g.hush() > 0.3f && g.hush() < 0.5f, "headphones: dead batteries still muffle a little");
    check(g.maskDescription().empty(), "mask: nothing to describe before it's on");
    in.pick = int(GearId::Mask);
    run(g, w, in, 1.0f / 60.0f);
    run(g, w, GearInput{}, 1.0f);
    check(g.maskBlend() > 0.99f && g.maskDescription() == maskInfo(MaskKind::Balaclava).description, "mask: on, and witnesses see it");
    GearInput cycle;
    cycle.maskCycle = true;
    g.step(cycle, w, 1.0f / 60.0f);
    check(g.kit().mask() == MaskKind::Hockey, "mask: the wheel's scroll swaps to the next one he owns");
    g.kit().give(GearId::Duffel);
    g.kit().setWorn(GearId::Duffel, true);
    check(g.carryingDescription() == "black duffel bag", "duffel: people remember a black bag");
}

void poses()
{
    const redline::physics::HumanoidRig rig;
    bool all = true;
    std::string bad;
    for (int i = 0; i < kGearCount; ++i) {
        const GearId id = GearId(i);
        if (gearInfo(id).carry != Carry::Hand)
            continue;
        redline::physics::HumanoidPose pose;
        GearHold h;
        h.pose = holdPoseFor(id);
        h.raise = 1.0f;
        applyGearHold(pose, h, rig, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        // Model space: he faces +Z. The grip must be in reach, in front of him, at a sane height.
        const bool ok = h.posed && h.gripModel.z > -0.15f && h.gripModel.y > 0.4f && h.gripModel.y < 1.85f &&
                        std::abs(h.gripModel.x) < 0.6f && std::abs(glm::length(h.forwardModel) - 1.0f) < 1e-3f &&
                        std::abs(glm::dot(h.forwardModel, h.upModel)) < 0.05f;
        if (!ok)
            bad += std::string(" ") + gearInfo(id).key;
        all &= ok;
    }
    check(all, "poses: every hand tool's grip is in front of him, in reach, pointing somewhere sane" + (bad.empty() ? "" : " (bad:" + bad + ")"));
    redline::physics::HumanoidPose pose;
    GearHold eyes;
    eyes.pose = HoldPose::Eyes;
    eyes.raise = 1.0f;
    applyGearHold(pose, eyes, rig, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    check(eyes.gripModel.y > 1.45f && eyes.gripModel.z > 0.05f, "poses: binoculars come up to the eyes");
}

void models()
{
    std::unordered_map<std::string, redline::MeshData> kitMeshes;
    std::string err;
    const bool ok = GearProps::loadKit(redline::assetPath("models/gear/gear_kit.gltf"), kitMeshes, &err);
    check(ok, "models: gear_kit.gltf loads" + (err.empty() ? "" : " (" + err + ")"));
    if (!ok)
        return;
    bool all = true;
    std::string missing;
    for (int i = 0; i < kGearCount; ++i) {
        const std::string node = gearInfo(GearId(i)).node;
        if (!kitMeshes.count(node) || kitMeshes[node].vertices.empty()) {
            all = false;
            missing += " " + node;
        }
    }
    for (int k = 0; k < kMaskCount; ++k) {
        const std::string node = maskInfo(MaskKind(k)).node;
        if (!kitMeshes.count(node)) {
            all = false;
            missing += " " + node;
        }
    }
    check(all, "models: every item and mask has a mesh" + (missing.empty() ? "" : " (missing:" + missing + ")"));
    // Sizes: the pry bar is ~90 cm long, the binoculars ~15 cm, nothing is a giant.
    auto extent = [&](const std::string& node) {
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const redline::Vertex& v : kitMeshes[node].vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
        return hi - lo;
    };
    const glm::vec3 bar = extent("prybar"), bino = extent("binoculars");
    const float barLen = std::max(bar.x, std::max(bar.y, bar.z)), binoLen = std::max(bino.x, std::max(bino.y, bino.z));
    check(barLen > 0.8f && barLen < 1.0f, "models: pry bar is ~36\" (" + std::to_string(barLen) + " m)");
    check(binoLen > 0.11f && binoLen < 0.2f, "models: binoculars are hand-sized (" + std::to_string(binoLen) + " m)");
}

void entry()
{
    // Every lock can be opened by something, and every break-in tool opens something.
    bool locks = true;
    for (int l = 0; l < kLockCount; ++l) {
        bool any = false;
        for (int t = 0; t < kGearCount; ++t)
            any |= entryMethod(GearId(t), LockKind(l)) != nullptr;
        locks &= any;
    }
    check(locks, "entry: every kind of lock has a way in");
    bool tools = true;
    for (GearId t : {GearId::PryBar, GearId::SlimJim, GearId::SnapGun, GearId::CutOffTool, GearId::KeyCloner, GearId::LockPicks,
                     GearId::ThermalDrill, GearId::GlassCutter, GearId::BoltCutters}) {
        bool any = false;
        for (int l = 0; l < kLockCount; ++l)
            any |= entryMethod(t, LockKind(l)) != nullptr;
        tools &= any;
    }
    check(tools, "entry: every break-in tool opens something");
    // The asks: snap gun silent on doors, slim jim only older cars, cut-off on containers, cloner on exotics.
    const EntryMethod* snap = entryMethod(GearId::SnapGun, LockKind::PinTumbler);
    const EntryMethod* pry = entryMethod(GearId::PryBar, LockKind::PinTumbler);
    check(snap && pry && snap->noiseMetres < 5.0f && snap->marks < 0.1f && pry->noiseMetres > 20.0f && pry->marks > 0.9f,
          "entry: the snap gun opens a door quietly and cleanly, the pry bar loudly with marks");
    check(!entryMethod(GearId::SnapGun, LockKind::HighSecurity), "entry: no snap gun on security pins");
    check(entryMethod(GearId::SlimJim, LockKind::CarRodLinkage) && !entryMethod(GearId::SlimJim, LockKind::CarModern) &&
              !entryMethod(GearId::SlimJim, LockKind::CarKeyless),
          "entry: the slim jim only works on older cars");
    check(entryMethod(GearId::CutOffTool, LockKind::ContainerBar) && entryMethod(GearId::CutOffTool, LockKind::ContainerBar)->consumes == 1,
          "entry: the cut-off tool opens containers, using up a wheel");
    check(entryMethod(GearId::KeyCloner, LockKind::CarKeyless) && entryMethod(GearId::KeyCloner, LockKind::CarKeyless)->noiseMetres == 0.0f,
          "entry: the key cloner takes an exotic silently");

    // An attempt: hold to work, picks lose ground when let go, the end can slip.
    EntryAttempt a;
    a.start(GearId::SnapGun, LockKind::PinTumbler, 12345u);
    EntryAttempt::Result r = EntryAttempt::Result::Working;
    float t = 0.0f;
    while (r == EntryAttempt::Result::Working && t < 20.0f) {
        r = a.step(true, 0.1f);
        t += 0.1f;
    }
    check(r != EntryAttempt::Result::Working && t > 5.5f && t < 6.6f, "entry: the snap gun takes ~6 s (" + std::to_string(t) + ")");
    EntryAttempt p;
    p.start(GearId::LockPicks, LockKind::PinTumbler, 7u);
    p.step(true, 10.0f);
    const float held = p.progress();
    p.step(false, 2.0f);
    check(p.progress() < held, "entry: letting go of the picks loses the set pins");
    EntryAttempt no;
    no.start(GearId::SlimJim, LockKind::CarKeyless, 1u);
    check(no.step(true, 1.0f) == EntryAttempt::Result::CantOpen, "entry: the wrong tool can't start");
    int alarms = 0, opened = 0;
    for (uint32_t seed = 1; seed <= 400; ++seed) {
        EntryAttempt g;
        g.start(GearId::GlassCutter, LockKind::CarModern, seed * 2654435761u);
        EntryAttempt::Result gr = EntryAttempt::Result::Working;
        while (gr == EntryAttempt::Result::Working)
            gr = g.step(true, 0.25f);
        alarms += gr == EntryAttempt::Result::Alarm;
        opened += gr == EntryAttempt::Result::Opened;
    }
    check(alarms > 240 && alarms < 320 && opened + alarms == 400,
          "entry: cutting a modern car's glass sets the alarm off ~70% of the time (" + std::to_string(alarms) + "/400)");
}

void detector()
{
    // Buried things are laid out per cell from the seed: the same every time, none on pavement.
    std::vector<BuriedFind> a, b, none;
    findsInCell(10, -4, Ground::Sand, 77, a);
    findsInCell(10, -4, Ground::Sand, 77, b);
    findsInCell(10, -4, Ground::None, 77, none);
    bool same = a.size() == b.size();
    for (size_t i = 0; same && i < a.size(); ++i)
        same = a[i].uid == b[i].uid && a[i].kind == b[i].kind && a[i].position == b[i].position;
    check(same && none.empty(), "detector: finds are the same for a seed and cell, none under pavement");
    int beach = 0, soil = 0, treasure = 0;
    std::vector<BuriedFind> many;
    for (int i = 0; i < 400; ++i) {
        many.clear();
        findsInCell(i, 3, Ground::Sand, 5, many);
        beach += int(many.size());
        for (const BuriedFind& f : many)
            treasure += findKinds()[size_t(f.kind)].value >= 100;
        many.clear();
        findsInCell(i, 3, Ground::Soil, 5, many);
        soil += int(many.size());
    }
    check(beach > soil * 2 && beach > 900 && beach < 1200, "detector: a beach holds ~2.6 targets per 6 m square, soil fewer (" +
                                                              std::to_string(beach) + " vs " + std::to_string(soil) + ")");
    check(treasure > 2 && treasure < beach / 15, "detector: real treasure is rare (" + std::to_string(treasure) + " of " +
                                                    std::to_string(beach) + ")");

    // A quarter 20 cm down answers loudly; 40 cm down it's gone; a nail is shown as iron.
    const std::unordered_set<uint64_t> dug;
    int quarter = 0, nail = 0;
    for (int i = 0; i < int(findKinds().size()); ++i) {
        if (std::string(findKinds()[size_t(i)].key) == "quarter")
            quarter = i;
        if (std::string(findKinds()[size_t(i)].key) == "nail")
            nail = i;
    }
    std::vector<BuriedFind> one{{42, quarter, {0.0f, 0.0f}, 0.2f}};
    const DetectorReading shallow = readCoil(one, {0.05f, 0.0f}, 0.05f, dug);
    one[0].depth = 0.4f;
    const DetectorReading deep = readCoil(one, {0.05f, 0.0f}, 0.05f, dug);
    one[0].depth = 0.2f;
    const DetectorReading aside = readCoil(one, {0.45f, 0.0f}, 0.05f, dug);
    check(shallow.signal > 0.6f && shallow.targetId == findKinds()[size_t(quarter)].targetId && !shallow.iron,
          "detector: a quarter 20 cm down rings loud with its ID");
    check(deep.signal == 0.0f && deep.targetId < 0, "detector: 40 cm down it's out of reach");
    check(aside.signal < 0.2f, "detector: 45 cm off to the side, barely a whisper");
    std::vector<BuriedFind> iron{{43, nail, {0.0f, 0.0f}, 0.05f}};
    check(readCoil(iron, {0.0f, 0.0f}, 0.05f, dug).iron, "detector: a nail reads as iron");
    check(toneForId(20) < toneForId(60) && toneForId(60) < toneForId(90), "detector: tones rise with the target ID");

    // In the game: sweep over a beach, a tone, dig it up, it stays dug (and saved).
    GearSystem g;
    GearKit& kit = g.kit();
    kit.give(GearId::MetalDetector);
    GearWorld w = quietWorld();
    w.seed = 5;
    w.ground = [](glm::vec2, float& h) {
        h = 0.0f;
        return Ground::Sand;
    };
    // Put the coil on top of the first find in a cell that has one.
    std::vector<BuriedFind> cell;
    int cx = 0;
    for (; cx < 200 && cell.empty(); ++cx) {
        cell.clear();
        findsInCell(cx, 0, Ground::Sand, 5, cell);
        cell.erase(std::remove_if(cell.begin(), cell.end(), [](const BuriedFind& f) { return f.depth > 0.18f; }), cell.end());
    }
    check(!cell.empty(), "detector: found a shallow target to test with");
    if (cell.empty())
        return;
    const BuriedFind target = cell.front();
    w.coil = {target.position.x, 0.05f, target.position.y};
    GearInput pick;
    pick.pick = int(GearId::MetalDetector);
    g.step(pick, w, 1.0f / 60.0f);
    bool toned = heard(g, GearSound::DetectTone);
    for (int i = 0; i < 30; ++i) {
        g.step({}, w, 1.0f / 60.0f);
        for (const GearEvent& e : g.events())
            toned |= e.sound == GearSound::DetectTone;
    }
    const bool ironNow = g.reading().iron;
    check(g.reading().signal > 0.45f && (toned || ironNow), "detector: over a target it answers (tone unless iron)");
    GearInput dig;
    dig.use = true;
    run(g, w, dig, 0.5f);
    check(g.digging() > 0.0f, "detector: holding use over it digs");
    run(g, w, dig, 8.0f);
    check(kit.dug().size() == 1 && g.digging() < 0.0f, "detector: dug up, marked dug");
    bool saved = false;
    for (const std::string& line : kit.save())
        if (line.rfind("gear_dug", 0) == 0) {
            GearKit back;
            saved = back.load(line) && back.dug().size() == kit.dug().size();
        }
    check(saved, "detector: dug finds are saved");
    check(!g.notice().empty(), "detector: says what it was: " + g.notice());
    // No ground (pavement, a building): nothing.
    w.ground = [](glm::vec2, float& h) {
        h = 0.0f;
        return Ground::None;
    };
    run(g, w, {}, 0.2f);
    check(g.reading().signal == 0.0f, "detector: silent over pavement");
}

} // namespace

int main()
{
    catalogue();
    kit();
    binoculars();
    camera();
    flashlight();
    lighterAndFirstAid();
    worn();
    poses();
    models();
    entry();
    detector();
    std::printf("\n%s: %d failed\n", g_failed ? "FAILED" : "PASSED", g_failed);
    return g_failed ? 1 : 0;
}
