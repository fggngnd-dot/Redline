// Headless checks of hand-to-hand fighting (no window).
//
//   * every style's combos are well formed, and presses walk them in order
//     (a boxer's one-two-hook, the kickboxer's Dutch drill finisher);
//   * the fight poses throw the hand or foot where the move goes, with no
//     broken (NaN) bones, for every move;
//   * the body model (fight/Impact.h): forces match the force-plate numbers,
//     hooks spin the head more than jabs, an average chin is rocked by a hook
//     but not a jab, running in hits harder, liver shots fold people a beat
//     late, leg kicks make a limp then buckle the leg, checks and blocks soak
//     most of it but cost balance, and Teo's chin outlasts a stranger's;
//   * on the island: punching someone hurts them and marks them as the
//     player's victim; a hothead who picks a fight lands blows on Teo (the
//     HUD gets yellow arrows); a raised guard takes less; a knife can be
//     taken off its owner; a gun in your hand can be wrestled away; dropped
//     guns sometimes go off; strangers fight each other and a crowd watches;
//     a held person slammed into a car is out cold and the car is dented.
//
// Run RedlineFightChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "World.h"
#include "fight/FightPose.h"
#include "fight/FightSystem.h"
#include "fight/Impact.h"
#include "fight/Styles.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glm/geometric.hpp>
#include <memory>
#include <set>
#include <string>

using namespace sandbox;
using namespace sandbox::fight;
using namespace redline::physics;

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

// Someone standing `dist` metres in front of the player, facing them.
// With `fighter`, only someone with the temper to fight (a hothead or trained), so the
// checks don't hang on who happens to walk by (it differs between builds).
// Ends every fight and clears guns lying about, so one scene can't spill into the next.
// The arena: one fixed spot on open pavement (where Teo stands when the checks start) that every
// scene starts from. Left to wander, Teo ends each scene somewhere new (thrown, swept, chasing
// someone), and the next one then plays out on a roof, in a road or by a wall.
bool g_haveArena = false;
glm::vec3 g_arena{0.0f};
float g_arenaYaw = 0.0f;

void calmFights(Simulation& sim)
{
    // A clean slate between scenes: wasted in the last one, he's taken to hospital first (that
    // runs with the emergency services, which the closed set otherwise keeps off), and no stars.
    if (sim.wasted()) {
        // (the wasted clock runs with the services step, which needs traffic on too)
        const bool services = sim.servicesEnabled, traffic = sim.trafficEnabled;
        sim.servicesEnabled = sim.trafficEnabled = true;
        for (int i = 0; i < 60 * 40 && sim.wasted(); ++i) {
            SimInput wake;
            wake.wakeUp = i % 30 == 0;
            sim.update(wake, Simulation::kStep);
        }
        sim.servicesEnabled = services;
        sim.trafficEnabled = traffic;
    }
    sim.setWanted(0);
    sim.fight().clear();
    if (g_haveArena && glm::length(sim.player().feet() - g_arena) > 0.5f) {
        sim.dropPlayerAt(g_arena.x, g_arena.z, g_arenaYaw, g_arena.y + 2.0f);
        SimInput idle;
        for (int i = 0; i < 30; ++i)
            sim.update(idle, Simulation::kStep);
        sim.fight().clear();
    }
    for (auto& pp : sim.pedestrians().people())
        if (pp->inFight) {
            pp->inFight = false;
            pp->state = Pedestrian::State::Walking;
            pp->stateTime = 0.0f;
        }
}

Pedestrian* standInFront(Simulation& sim, float dist, uint32_t skip = 0, bool fighter = false)
{
    const glm::vec3 feet = sim.player().feet();
    const float yaw = sim.player().yaw();
    const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
    Pedestrian* best = nullptr;
    float bestD = 1e9f;
    for (auto& pp : sim.pedestrians().people()) {
        Pedestrian& p = *pp;
        if (p.id == skip || p.role != Pedestrian::Role::Civilian || p.stationed || p.hidden || p.inFight ||
            p.state != Pedestrian::State::Walking || p.wounds.hurt())
            continue;
        if (fighter && sim.fight().temper(p) != Temper::Hothead && sim.fight().temper(p) != Temper::Trained)
            continue;
        const float d = glm::length(p.position - feet);
        if (d < bestD) {
            bestD = d;
            best = &p;
        }
    }
    if (!best)
        return nullptr;
    best->position = feet + fwd * dist;
    best->yaw = yaw + 3.14159265f;
    best->state = Pedestrian::State::Idle;
    best->stateTime = 0.0f;
    best->velocity = glm::vec2(0.0f);
    // A fresh mind too: a reaction still due from something they saw on the way (the scene
    // before) would otherwise go off a moment later and send them running mid-scene.
    best->reactIn = -1.0f;
    best->fear = 0.0f;
    // And a fresh body: in the arena the same few people get picked scene after scene, and one
    // still winded or off balance from the last would back off instead of fighting.
    sim.fight().forgetBody(best->id);
    return best;
}


// Puts Teo somewhere a person standing next to him stays next to him: not on a roof or a ledge
// (where the scenes before can leave him), from which anyone placed beside him drops to the street.
// Clears a ring round Teo of everyone but `keep`: whoever's nearest in front of him is who F
// grabs, so a passer-by stepping between them changes the scene.
void clearAround(Simulation& sim, uint32_t keep, float radius)
{
    const glm::vec3 feet = sim.player().feet();
    for (auto& pp : sim.pedestrians().people()) {
        Pedestrian& p = *pp;
        if (p.id == keep || p.role != Pedestrian::Role::Civilian || p.inFight)
            continue;
        const glm::vec3 d = p.position - feet;
        const float len = glm::length(glm::vec2(d.x, d.z));
        if (len < radius)
            p.position = feet + glm::vec3(d.x, 0.0f, d.z) / std::max(len, 0.1f) * (radius + 2.0f);
    }
}

void onTheStreet(Simulation& sim)
{
    SimInput idle;
    const glm::vec3 was = sim.player().feet();
    const float wasYaw = sim.player().yaw();
    for (int k = 0; k < 13; ++k) {
        if (k > 0) {
            const float a = float(k) * 0.9f, r = 30.0f + 12.0f * float(k);
            sim.dropPlayerAt(was.x + std::cos(a) * r, was.z + std::sin(a) * r, wasYaw, 60.0f);
            run(sim, idle, 0.5f);
        }
        Pedestrian* near = standInFront(sim, 3.0f);
        run(sim, idle, 0.1f);
        const bool level = near && std::abs(near->position.y - sim.player().feet().y) < 0.6f;
        calmFights(sim);
        if (level)
            return;
    }
}

} // namespace

int main()
{
    std::printf("Styles and combos:\n");
    {
        int moves = 0, bad = 0;
        for (int s = 0; s < kStyleCount; ++s) {
            const StyleInfo& si = styleInfo(StyleId(s));
            for (const Combo& c : si.combos) {
                ++moves;
                if (std::strlen(c.presses) != c.moves.size())
                    ++bad;
            }
        }
        check(bad == 0, "every combo has one move per press (" + std::to_string(moves) + " combos)", bad);
        std::string presses, name;
        bool fin = false;
        const MoveId a = nextMove(StyleId::Boxing, presses, 'L', fin, name);
        const MoveId b = nextMove(StyleId::Boxing, presses, 'L', fin, name);
        const MoveId c = nextMove(StyleId::Boxing, presses, 'L', fin, name);
        check(a == MoveId::Jab && b == MoveId::Cross && c == MoveId::LeadHook && fin && name == "One-two-hook",
              "boxing: L L L = jab, cross, hook (\"" + name + "\")", 0);
        presses.clear();
        for (char p : std::string("LLL"))
            nextMove(StyleId::Kickboxing, presses, p, fin, name);
        const MoveId k = nextMove(StyleId::Kickboxing, presses, 'K', fin, name);
        check(k == MoveId::LowKick && fin && name == "Dutch drill", "kickboxing: L L L K ends the Dutch drill with a low kick", 0);
        presses.clear();
        const MoveId t = nextMove(StyleId::Taekwondo, presses, 'K', fin, name);
        check(t == MoveId::FrontKick, "taekwondo opens with a front kick", 0);
    }

    std::printf("Poses:\n");
    {
        HumanoidRig rig;
        int nan = 0;
        float jabReach = 0.0f, headKickHeight = 0.0f, lowKickHeight = 9.0f;
        for (int m = 0; m < kMoveCount; ++m) {
            Stance st;
            st.mode = moveInfo(MoveId(m)).grapple ? Stance::Mode::Clinch : Stance::Mode::Stand;
            st.move = uint8_t(m);
            const MoveInfo& mi = moveInfo(MoveId(m));
            st.windup = mi.windup;
            st.active = mi.active;
            st.recovery = mi.recovery;
            st.moveTime = mi.windup + mi.active * 0.5f;
            HumanoidPose pose;
            applyStance(pose, st, rig);
            std::array<BoneTransform, BoneCount> bones;
            rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), bones);
            for (const BoneTransform& b : bones)
                if (std::isnan(b.position.x + b.position.y + b.position.z + b.rotation.w))
                    ++nan;
            const glm::vec3 handL = bones[ForeArmL].position + bones[ForeArmL].rotation * glm::vec3(0, -0.36f, 0);
            const glm::vec3 footR = bones[FootR].position;
            if (MoveId(m) == MoveId::Jab)
                jabReach = handL.z;
            if (MoveId(m) == MoveId::HeadKick)
                headKickHeight = footR.y;
            if (MoveId(m) == MoveId::LowKick)
                lowKickHeight = footR.y;
        }
        check(nan == 0, "no broken bones in any move's pose", nan);
        check(jabReach > 0.5f, "a jab puts the lead fist well out in front (m)", jabReach);
        check(headKickHeight > 1.2f, "a head kick lifts the foot head high (m)", headKickHeight);
        check(lowKickHeight < 0.75f, "a low kick stays low (m)", lowKickHeight);
    }

    std::printf("Bodies and impact:\n");
    {
        auto near = [](float v, float want) { return std::abs(v - want) / want < 0.05f; };
        const float jab = referenceForce(MoveId::Jab), cross = referenceForce(MoveId::Cross), hook = referenceForce(MoveId::RearHook);
        check(near(jab, 1645.0f), "a jab lands like the force plate's (N)", jab);
        check(near(cross, 2425.0f), "a cross too (N)", cross);
        check(near(hook, 2624.0f), "and a rear hook (N)", hook);
        auto standing = [](MoveId m, float closing = 0.0f) {
            StrikeIn in;
            in.move = m;
            in.closing = closing;
            return strikeForce(in);
        };
        const float jr = standing(MoveId::Jab).headRotation, cr = standing(MoveId::Cross).headRotation,
                    hr = standing(MoveId::LeadHook).headRotation;
        check(hr > cr && cr > jr, "a hook spins the head more than a cross, a cross more than a jab (rad/s^2)", hr);
        auto headShot = [&](MoveId m, float chin) {
            FightBody b;
            b.chin = chin;
            Landing at;
            at.target = Target::Head;
            StrikeIn in;
            in.move = m;
            return takeBlow(b, in, strikeForce(in), at, 0.0f).head;
        };
        check(headShot(MoveId::Jab, 1.0f) == HeadResult::Nothing, "an average chin shrugs off a jab", 0);
        check(headShot(MoveId::RearHook, 1.0f) != HeadResult::Nothing, "but a clean rear hook rocks it", 0);
        check(headShot(MoveId::RearHook, 1.6f) == HeadResult::Nothing, "Teo's chin takes that hook", 0);
        check(headShot(MoveId::HeadKick, 1.0f) == HeadResult::Out, "a flush head kick switches the lights off", 0);
        const float run = standing(MoveId::Cross, 5.0f).newtons, still = standing(MoveId::Cross).newtons;
        check(run > still * 1.25f, "a cross thrown running in hits harder than one standing (x)", run / still);
        {
            FightBody b;
            Landing at;
            at.target = Target::Body;
            at.liverSide = true;
            StrikeIn in;
            in.move = MoveId::BodyHook;
            const StrikeForce f = strikeForce(in);
            const BlowResult a = takeBlow(b, in, f, at, 0.0f);
            const BlowResult c = takeBlow(b, in, f, at, 0.0f);
            check(!a.fold && c.fold && b.foldIn > 0.3f, "two body hooks under the ribs fold them, a beat later (s)", b.foldIn);
            FightBody other;
            at.liverSide = false;
            takeBlow(other, in, f, at, 0.0f);
            takeBlow(other, in, f, at, 0.0f);
            takeBlow(other, in, f, at, 0.0f);
            check(other.foldIn < 0.0f, "the same shots on the other side don't", other.liver);
        }
        {
            FightBody b;
            Landing at;
            at.target = Target::Legs;
            StrikeIn in;
            in.move = MoveId::LowKick;
            const StrikeForce f = strikeForce(in);
            const BlowResult k1 = takeBlow(b, in, f, at, 0.0f);
            const BlowResult k2 = takeBlow(b, in, f, at, 0.0f);
            const float legs2 = b.legs();
            const BlowResult k3 = takeBlow(b, in, f, at, 0.0f);
            check(!k1.legBuckles && !k2.legBuckles && legs2 < 0.7f, "two low kicks: limping (legs)", legs2);
            check(k3.legBuckles, "the third buckles the leg", b.leg[0]);
            FightBody c;
            at.checked = true;
            at.blocked = 0.75f;
            takeBlow(c, in, f, at, 0.0f);
            check(c.leg[0] < b.leg[0] * 0.25f, "a checked kick barely hurts the leg", c.leg[0]);
        }
        {
            FightBody b;
            Landing at;
            at.target = Target::Head;
            at.blocked = 0.85f;
            StrikeIn in;
            in.move = MoveId::RearHook;
            const BlowResult r = takeBlow(b, in, strikeForce(in), at, 0.0f);
            check(r.head == HeadResult::Nothing && b.balance < 100.0f, "a hook on the guard: no damage, but balance lost", b.balance);
            FightBody t;
            Landing body;
            body.target = Target::Body;
            StrikeIn teep;
            teep.move = MoveId::Teep;
            const BlowResult w = takeBlow(t, teep, strikeForce(teep), body, 0.0f);
            check(w.winded && t.balance < 70.0f, "a teep to the gut winds them and knocks them off balance", t.balance);
        }
        check(whiffBalanceCost(MoveId::TornadoKick) > whiffBalanceCost(MoveId::Jab) * 3.0f,
              "missing a tornado kick costs far more balance than missing a jab", whiffBalanceCost(MoveId::TornadoKick));
    }

    std::printf("Damage that lasts:\n");
    {
        auto blow = [](FightBody& b, MoveId m, Target t, int side) {
            Landing at;
            at.target = t;
            at.side = side;
            StrikeIn in;
            in.move = m;
            return takeBlow(b, in, strikeForce(in), at, 0.0f);
        };
        FightBody b;
        const BlowResult e = blow(b, MoveId::Elbow, Target::Head, 1);
        check(e.cutOpened && b.cut[1] > 0.9f && b.bleed[1] > 0.0f, "an elbow splits the skin over the eye", b.cut[1]);
        check(b.sight(1) < 0.7f, "and the blood running into it costs sight on that side", b.sight(1));
        b.recover(70.0f, true);
        check(b.bleed[1] <= 0.0f && b.cut[1] > 0.5f, "a minute later the bleeding stops; the cut's still there", b.cut[1]);
        const BlowResult j = blow(b, MoveId::Jab, Target::Head, 1);
        check(j.cutReopened && b.bleed[1] > 0.0f, "a plain jab on it opens it again", j.cutReopened);

        FightBody h;
        bool shut = false;
        for (int i = 0; i < 8 && !shut; ++i) {
            shut = blow(h, MoveId::LeadHook, Target::Head, 0).eyeShut;
            h.recover(5.0f, true);
            h.rocked = 0.0f;
        }
        check(shut && h.sight(0) < 0.2f && h.sight(1) > 0.95f, "hooks on one side swell that eye shut (and only that one)", h.sight(0));

        FightBody n;
        bool broke = false;
        for (int i = 0; i < 6 && !broke; ++i)
            broke = blow(n, MoveId::Cross, Target::Head, 0).noseBroke;
        check(broke && n.breathing() < 0.9f, "straight crosses break the nose: breathing through the mouth", n.breathing());
        FightBody blocked;
        {
            Landing at;
            at.target = Target::Head;
            at.blocked = 1.0f;
            StrikeIn in;
            in.move = MoveId::Cross;
            for (int i = 0; i < 6; ++i)
                takeBlow(blocked, in, strikeForce(in), at, 0.0f);
        }
        check(!blocked.noseBroken() && blocked.cut[0] <= 0.0f && blocked.swelling[0] < 0.1f, "the same crosses into a guard mark nothing",
              blocked.swelling[0]);

        FightBody r;
        bool cracked = false;
        float before = 0.0f, after = 0.0f;
        for (int i = 0; i < 10 && !cracked; ++i) {
            const float b0 = r.body;
            cracked = blow(r, MoveId::BodyKick, Target::Body, 0).ribsCracked;
            before = r.body - b0;
        }
        {
            const float b0 = r.body;
            blow(r, MoveId::BodyKick, Target::Body, 0);
            after = r.body - b0;
        }
        check(cracked && after > before * 1.3f, "body kicks crack ribs; after that, body shots hurt far more (x)", before > 0.0f ? after / before : 0.0f);

        FightBody all = b;
        all.swelling[0] = h.swelling[0];
        all.nose = n.nose;
        all.ribs = r.ribs;
        all.heal(30.0f);
        check(all.cut[1] <= 0.0f && all.sight(0) > 0.95f, "a day and a bit later the cut's closed and the eye's open", all.sight(0));
        check(all.noseBroken() && all.ribsCracked(), "but the nose and the ribs take weeks", all.ribs);
        all.heal(24.0f * 40.0f);
        check(!all.noseBroken() && !all.ribsCracked() && all.breathing() > 0.99f, "six weeks on: healed", all.breathing());
    }

    std::printf("Dropped guns:\n");
    {
        using W = combat::WeaponId;
        const float safe = dropFireChance(int(W::Pistol), true, true, 5.5f);
        const float unsafe = dropFireChance(int(W::Pistol), false, true, 5.5f);
        check(safe < 0.005f, "a drop-safe pistol from head height almost never fires", safe);
        check(unsafe > 0.1f, "an old or cheap one sometimes does", unsafe);
        check(dropFireChance(int(W::Pistol), false, true, 2.0f) == 0.0f, "not from knee height", 0);
        check(dropFireChance(int(W::Pistol), false, false, 6.0f) == 0.0f, "and never with nothing in the chamber", 0);
        check(dropFireChance(int(W::Smg), false, true, 5.5f) > unsafe, "open-bolt SMGs slam-fire more readily than pistols",
              dropFireChance(int(W::Smg), false, true, 5.5f));
        check(dropSafeShare(int(W::Pistol)) > 0.8f, "most pistols on the street are drop safe", dropSafeShare(int(W::Pistol)));
    }

    std::printf("On the island:\n");
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    sim.fight().ambient = false;
    // A closed set: no traffic, no emergency services, nobody coming for Teo, unless a scene is
    // about them. Every machine plays the street out a little differently (a car through the
    // scene, a witness's 911 call, units arriving), and none of that is what these check.
    sim.trafficEnabled = false;
    sim.servicesEnabled = false;
    // No school buses, landscapers or street vendors turning up on their own: who's nearest to
    // Teo (and so who picks the fight) shifts with every extra person on the street.
    sim.city().scheduledRuns = false;
    // Nor relatives of people hurt in earlier scenes coming for Teo in the middle of a later one.
    sim.revengeEnabled = false;
    SimInput idle;
    run(sim, idle, 6.0f);
    // FIGHT_SHIFT=N: N extra frames before the first scene, so every scene after plays out on a
    // slightly different street (for soaking the checks: the same asserts must hold on all of them).
    if (const char* shift = std::getenv("FIGHT_SHIFT"))
        for (int i = 0, n = std::atoi(shift); i < n; ++i)
            sim.update(idle, Simulation::kStep);
    g_arena = sim.player().feet();
    g_arenaYaw = sim.player().yaw();
    g_haveArena = true;

    // --- Punching someone ---
    {
        Pedestrian* p = standInFront(sim, 0.95f);
        check(p != nullptr, "someone to punch", p ? 1 : 0);
        if (p) {
            const uint32_t id = p->id;
            for (int i = 0; i < 8; ++i) {
                SimInput in;
                in.fight.strike = true;
                sim.update(in, Simulation::kStep);
                run(sim, idle, 0.3f);
            }
            Pedestrian* q = sim.pedestrians().find(id);
            check(q && q->wounds.hurt(), "punches land: they're bruised", q ? double(q->wounds.wounds.size()) : -1.0);
            check(q && q->hurtByPlayer, "and it was the player who did it (for witnesses)", 0);
        }
        run(sim, idle, 3.0f);
    }

    // --- A swing that misses someone right there is still an assault: they react ---
    {
        // (whoever's picked may already be running from the punches before: the swing is on
        // someone else then)
        calmFights(sim); // (a clean start: out of the last fight, breath back)
        run(sim, idle, 1.0f);
        bool found = false, missed = false, saw = false;
        double witnessed = -1.0;
        uint32_t skip = 0;
        for (int attempt = 0; attempt < 3 && !(found && missed && saw); ++attempt) {
            Pedestrian* p = standInFront(sim, 2.0f, skip); // just out of reach
            found = p != nullptr;
            if (!p)
                break;
            const uint32_t id = p->id;
            skip = id;
            clearAround(sim, id, 4.0f); // (the swing is at them, not at someone nearer)
            SimInput in;
            in.fight.strike = true;
            sim.update(in, Simulation::kStep);
            run(sim, idle, 1.5f);
            Pedestrian* q = sim.pedestrians().find(id);
            missed = q && !q->wounds.hurt();
            saw = q && q->witnessed != 0 && q->witnessedCrime;
            witnessed = q ? double(q->witnessed) : -1.0;
            run(sim, idle, 1.0f);
        }
        check(found, "someone just out of reach", found);
        check(missed, "the punch misses", missed);
        check(saw, "but they saw an assault (and can call it in)", witnessed);
        run(sim, idle, 3.0f);
    }

    // --- Someone picks a fight: yellow arrows, health down; a guard takes less ---
    {
        sim.changeHealth(100.0f);
        sim.dropPlayerAt(sim.player().feet().x + 40.0f, sim.player().feet().z + 10.0f, sim.player().yaw());
        run(sim, idle, 2.0f);
        sim.takeAttacks();
        // (no police for this one: a unit turning up mid-fight, sooner or later depending on traffic,
        // decides whether the hothead swings at all)
        sim.setWanted(0);
        sim.servicesEnabled = false;
        const bool picked = sim.pickFight(0);
        check(picked, "a hothead picks a fight", picked);
        // Bring whoever picked it face to face: the walk over (round parked cars, through a crowd)
        // takes a different time on every machine and isn't what this scene is about.
        for (uint32_t who : sim.fight().fightingPlayer())
            if (Pedestrian* q = sim.pedestrians().find(who)) {
                const float yaw = sim.player().yaw();
                q->position = sim.player().feet() + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 1.3f;
                q->yaw = yaw + 3.14159265f;
                q->velocity = glm::vec2(0.0f);
                break;
            }
        int melee = 0;
        float lowest = 100.0f;
        for (int i = 0; i < 60 * 20; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const hud::Attack& a : sim.takeAttacks())
                melee += a.kind == hud::AttackKind::Melee ? 1 : 0;
            lowest = std::min(lowest, sim.health());
            if (sim.player().state() != Player::State::OnFoot)
                sim.changeHealth(0.0f);
        }
        check(melee > 0, "their blows reach Teo and show yellow damage arrows", melee);
        check(lowest < 100.0f, "and cost health", lowest);
        sim.servicesEnabled = false; // (back to the closed set)
    }

    // --- The body in a real fight: Teo's blows leave marks on their body, a miss costs his balance ---
    {
        calmFights(sim);
        sim.changeHealth(100.0f);
        run(sim, idle, 1.0f);
        for (int i = 0; i < 60 * 12 && sim.player().state() != Player::State::OnFoot; ++i)
            sim.update(idle, Simulation::kStep); // (the hothead may have had him down)
        Pedestrian* p = standInFront(sim, 0.95f);
        check(p != nullptr, "someone to hit", p ? 1 : 0);
        if (p) {
            const uint32_t id = p->id;
            // (squared up and trained, so they stand there and take it rather than run off: running ends
            // the fight, and with it the body's tally)
            sim.fight().engage(*p, 0, true, false);
            sim.fight().setFighter(id, StyleId::Boxing, Temper::Trained, 0.3f);
            bool marked = false;
            float balance = 100.0f;
            for (int i = 0; i < 8 && !marked; ++i) {
                SimInput in;
                if (i % 2)
                    in.fight.kick = true;
                else
                    in.fight.strike = true;
                sim.update(in, Simulation::kStep);
                for (int k = 0; k < 21 && !marked; ++k) {
                    sim.update(idle, Simulation::kStep);
                    const FightBody* b = sim.fight().bodyOf(id);
                    marked = b && (b->balance < 99.0f || b->leg[0] > 0.0f || b->leg[1] > 0.0f || b->body > 0.0f || b->chinWear > 0.0f);
                    if (b)
                        balance = b->balance;
                }
            }
            check(marked, "their body keeps score (balance, legs, ribs, chin)", balance);
        }
        calmFights(sim);
        run(sim, idle, 2.0f);
        // Throw a spinning kick at nobody.
        const float before = sim.fight().playerBody().balance;
        sim.fight().setStyle(StyleId::Taekwondo);
        bool spun = false;
        for (int i = 0; i < 4 && !spun; ++i) {
            SimInput in;
            in.fight.kick = true;
            sim.update(in, Simulation::kStep);
            for (int k = 0; k < 50; ++k) {
                sim.update(idle, Simulation::kStep);
                if (sim.fight().playerBody().balance < before - 5.0f)
                    spun = true;
            }
        }
        check(spun, "kicking air pulls Teo off balance", sim.fight().playerBody().balance);
        sim.fight().setStyle(StyleId::Mma);
        calmFights(sim);
        run(sim, idle, 3.0f);
    }

    // --- Defence that pays: sprawls, caught kicks, counters, reading spam ---
    {
        // A trained fighter squared up to Teo, 1.1 m away.
        auto opponent = [&](StyleId style) -> uint32_t {
            calmFights(sim);
            sim.changeHealth(100.0f);
            run(sim, idle, 1.5f);
            for (int i = 0; i < 60 * 12 && sim.player().state() != Player::State::OnFoot; ++i)
                sim.update(idle, Simulation::kStep);
            onTheStreet(sim); // (somewhere a person put in front of him stays standing there)
            Pedestrian* p = standInFront(sim, 1.1f);
            if (!p)
                return 0;
            sim.fight().engage(*p, 0, true, false);
            sim.fight().setFighter(p->id, style, Temper::Trained, 0.8f);
            clearAround(sim, p->id, 3.0f); // (nobody else's jaw in the way)
            return p->id;
        };
        auto force = [&](uint32_t id, MoveId m) {
            for (int i = 0; i < 180; ++i) {
                if (sim.fight().forceMove(id, m))
                    return true;
                sim.update(idle, Simulation::kStep);
            }
            return false;
        };
        SimInput guard;
        guard.fight.guard = guard.combat.aim = true;

        // A wrestler shoots; Teo sprawls (dodge + back) and stays up.
        uint32_t id = opponent(StyleId::Wrestling);
        check(id != 0, "a wrestler squares up", id);
        int before = sim.fight().stats().sprawls;
        if (id && force(id, MoveId::DoubleLeg)) {
            SimInput sprawl = guard;
            sprawl.fight.dodge = true;
            sprawl.move = glm::vec2(0.0f, -1.0f);
            sim.update(sprawl, Simulation::kStep);
            run(sim, guard, 1.0f);
            check(sim.fight().stats().sprawls > before && sim.player().state() == Player::State::OnFoot,
                  "Teo sprawls on the shot and stays on his feet", sim.fight().stats().sprawls - before);
        } else {
            check(false, "the wrestler shoots", 0);
        }
        // Same shot, no sprawl: Teo goes down.
        id = opponent(StyleId::Wrestling);
        if (id && force(id, MoveId::DoubleLeg)) {
            bool down = false;
            for (int i = 0; i < 70 && !down; ++i) {
                sim.update(idle, Simulation::kStep);
                down = sim.player().state() != Player::State::OnFoot;
            }
            check(down, "without one, the double leg takes him down", down);
        } else {
            check(false, "the wrestler shoots again", 0);
        }

        // A body kick into a raised guard: caught, then swept off the other leg.
        id = opponent(StyleId::MuayThai);
        before = sim.fight().stats().catches;
        if (id && force(id, MoveId::BodyKick)) {
            bool held = false;
            for (int i = 0; i < 40 && !held; ++i) {
                sim.update(guard, Simulation::kStep);
                held = sim.fight().playerHoldsLeg();
            }
            check(held && sim.fight().stats().catches > before, "Teo catches the body kick under his arm", held);
            SimInput sweep;
            sweep.fight.kick = true;
            sim.update(sweep, Simulation::kStep);
            bool dropped = false;
            for (int i = 0; i < 70 && !dropped; ++i) {
                sim.update(idle, Simulation::kStep);
                const Pedestrian* q = sim.pedestrians().find(id);
                dropped = q && q->state == Pedestrian::State::Ragdoll;
            }
            check(dropped, "and sweeps the leg he's standing on", dropped);
        } else {
            check(false, "the kick comes", 0);
        }

        // A parried cross opens the style's counter.
        id = opponent(StyleId::Boxing);
        sim.fight().setStyle(StyleId::Boxing);
        before = sim.fight().stats().parries;
        if (id && force(id, MoveId::Cross)) {
            bool open = false;
            for (int i = 0; i < 30 && !open; ++i) {
                sim.update(guard, Simulation::kStep);
                open = sim.fight().playerCounterWindow() > 0.0f;
            }
            check(open && sim.fight().stats().parries > before, "a guard raised just in time parries the cross", open);
            SimInput hit;
            hit.fight.strike = true;
            const int counters = sim.fight().stats().counters;
            sim.update(hit, Simulation::kStep);
            check(sim.fight().stats().counters > counters && sim.fight().playerMove() == styleInfo(StyleId::Boxing).counter,
                  "and the strike after it is boxing's counter", int(sim.fight().playerMove()));
        } else {
            check(false, "the cross comes", 0);
        }
        // A slipped jab opens one too.
        id = opponent(StyleId::Boxing);
        before = sim.fight().stats().dodges;
        if (id && force(id, MoveId::Jab)) {
            SimInput slip = guard;
            slip.fight.dodge = true;
            slip.move = glm::vec2(1.0f, 0.0f);
            sim.update(slip, Simulation::kStep);
            run(sim, idle, 0.25f);
            check(sim.fight().stats().dodges > before, "a slip makes the jab miss and opens a counter", sim.fight().stats().dodges - before);
        } else {
            check(false, "the jab comes", 0);
        }
        // Throw the same jab over and over and a trained man starts reading it.
        // (the street is live: if a car or a stranger takes them out of it, square up to someone else)
        before = sim.fight().stats().reads;
        for (int attempt = 0; attempt < 6 && sim.fight().stats().reads == before; ++attempt) {
            id = opponent(StyleId::Kickboxing);
            for (int i = 0; id && i < 16 && sim.fight().stats().reads == before; ++i) {
                // (a kickboxer fights back: if he's put Teo down, the next jab waits till he's up)
                for (int w = 0; w < 60 * 5 && sim.player().state() != Player::State::OnFoot; ++w)
                    sim.update(idle, Simulation::kStep);
                const Pedestrian* q = sim.pedestrians().find(id);
                if (!q || !q->inFight)
                    break;
                // (wait for them to come back in range if the last one backed them off)
                for (int w = 0; w < 120 && glm::length(glm::vec2(q->position.x - sim.player().feet().x, q->position.z - sim.player().feet().z)) > 1.5f; ++w)
                    sim.update(idle, Simulation::kStep);
                SimInput jab;
                jab.fight.strike = true;
                sim.update(jab, Simulation::kStep);
                run(sim, idle, 1.1f);
            }
        }
        check(sim.fight().stats().reads > before, "jab, jab, jab, jab: they start reading it", sim.fight().stats().reads - before);
        sim.fight().setStyle(StyleId::Mma);
        calmFights(sim);
        run(sim, idle, 4.0f);
    }

    // --- Holds on Teo: the clinch, takedowns, the mount, chokes (and getting out) ---
    {
        using Hold = FightSystem::Hold;
        sim.godMode = true;
        // These scenes are about the holds, not the law: the beatings bring police (sooner since
        // people sit in passing traffic and see more), and an arrest mid-hold ends it.
        sim.setWanted(0);
        sim.servicesEnabled = false;
        // On open pavement: thrown or swept near a roof edge, he goes over it.
        onTheStreet(sim);
        auto upAgain = [&]() {
            for (int i = 0; i < 60 * 12 && sim.player().state() != Player::State::OnFoot; ++i)
                sim.update(idle, Simulation::kStep);
        };
        auto opponent = [&](StyleId style) -> uint32_t {
            calmFights(sim);
            sim.setWanted(0);
            upAgain();
            run(sim, idle, 1.0f);
            Pedestrian* p = standInFront(sim, 1.0f);
            if (!p)
                return 0;
            sim.fight().engage(*p, 0, true, false);
            sim.fight().setFighter(p->id, style, Temper::Trained, 0.8f);
            clearAround(sim, p->id, 3.0f); // (nobody else's jaw in the way)
            return p->id;
        };
        auto until = [&](float seconds, const SimInput& in, auto&& done) {
            for (int i = 0; i < int(seconds * 60.0f); ++i) {
                sim.update(in, Simulation::kStep);
                if (done())
                    return true;
            }
            return false;
        };
        const auto& stats = sim.fight().stats();

        // A wrestler ties him up; mashing for underhooks, then F, gets him out.
        uint32_t id = opponent(StyleId::Wrestling);
        bool tied = id && sim.fight().startHold(id, Hold::Clinch) &&
                    until(0.5f, idle, [&] { return sim.fight().playerHold() == Hold::Clinch; });
        check(tied, "a wrestler ties Teo up in the clinch", tied);
        if (tied) {
            const int escapes = stats.teoEscapes;
            bool free = false;
            for (int i = 0; i < 60 * 6 && !free; ++i) {
                SimInput in;
                in.fight.strike = i % 5 == 0;
                in.enterExit = i % 5 == 2 && sim.fight().holdPosition() < -35.0f;
                sim.update(in, Simulation::kStep);
                free = sim.fight().playerHold() == Hold::None;
            }
            check(free && stats.teoEscapes > escapes && sim.player().state() == Player::State::OnFoot,
                  "fighting for underhooks, then F: he breaks free", sim.fight().holdPosition());
        }

        // Left in there doing nothing: thrown, and the wrestler follows him down.
        id = opponent(StyleId::Wrestling);
        if (id && sim.fight().startHold(id, Hold::Clinch)) {
            const int downs = stats.takedownsOnTeo;
            // (a knee in the clinch can drop him for a moment too: it's the throw this waits for)
            const bool thrown = until(14.0f, idle, [&] {
                return sim.player().state() != Player::State::OnFoot &&
                       (stats.takedownsOnTeo > downs || sim.fight().playerHold() == Hold::Mounted);
            });
            if (!thrown)
                std::printf("    (hold %d, position %.0f)\n", int(sim.fight().playerHold()), sim.fight().holdPosition());
            check(thrown, "doing nothing in the clinch, he ends up on the floor", stats.takedownsOnTeo - downs);
            run(sim, idle, 0.2f);
            check(sim.fight().playerHold() == Hold::Mounted && sim.player().pinned, "and the wrestler lands on top of him (the mount)",
                  int(sim.fight().playerHold()));
            // Bridge and shrimp out from under.
            bool out = false;
            for (int i = 0; i < 60 * 10 && !out; ++i) {
                SimInput in;
                in.enterExit = i % 20 == 0;
                in.fight.kick = i % 20 == 10;
                sim.update(in, Simulation::kStep);
                out = sim.fight().playerHold() != Hold::Mounted;
            }
            check(out && sim.fight().playerHold() == Hold::Guard, "bridging and shrimping: out from under the mount, into his guard",
                  sim.fight().holdPosition());
            // From guard: sweep them (F to off-balance, best right after they punch); he comes up on top.
            const int sweeps = stats.teoSweeps;
            bool swept = false;
            for (int i = 0; i < 60 * 10 && !swept && sim.fight().playerHold() == Hold::Guard; ++i) {
                SimInput in;
                in.enterExit = i % 16 == 0;
                sim.update(in, Simulation::kStep);
                swept = stats.teoSweeps > sweeps;
            }
            check(swept, "a sweep from guard", stats.teoSweeps - sweeps);
            const bool onTop = until(8.0f, idle, [&] { return sim.fight().teoOnTop(); });
            check(onTop && sim.fight().teoGround() == FightSystem::GroundPos::Mount, "and he comes up mounted on them",
                  int(sim.fight().teoGround()));
            run(sim, idle, 0.5f);
            // A body shot taken from their guard can still be coming (a liver shot folds him a beat later): let it
            // land while he's on top, where it only winds him, so what follows is the stand-up alone. (Due just
            // after he stood, it folded him and the wrestler had the mount again: the Windows runs of PR 395.)
            until(1.5f, idle, [&] { return sim.fight().playerBody().foldIn < 0.0f; });
            {
                SimInput stand;
                stand.fight.dodge = true;
                sim.update(stand, Simulation::kStep);
            }
            check(!sim.fight().teoOnTop(), "Space: he stands up off them", sim.fight().teoOnTop());
            run(sim, idle, 1.0f);
            upAgain();
            check(sim.player().state() == Player::State::OnFoot, "and back on his feet", int(sim.player().state()));
        } else {
            check(false, "the wrestler gets hold of him", 0);
        }

        // Out from under the mount into guard, then the technical stand-up (Space).
        id = opponent(StyleId::Wrestling);
        if (id && sim.fight().startHold(id, Hold::Mounted) && until(3.0f, idle, [&] { return sim.fight().playerHold() == Hold::Mounted; })) {
            for (int i = 0; i < 60 * 10 && sim.fight().playerHold() == Hold::Mounted; ++i) {
                SimInput in;
                in.enterExit = i % 20 == 0;
                in.fight.kick = i % 20 == 10;
                sim.update(in, Simulation::kStep);
            }
            bool stood = false;
            for (int i = 0; i < 60 * 6 && sim.fight().playerHold() == Hold::Guard && !stood; ++i) {
                SimInput in;
                in.fight.strike = i % 10 == 0;
                in.fight.dodge = i % 10 == 5 && sim.fight().holdPosition() < 0.0f;
                sim.update(in, Simulation::kStep);
                stood = sim.fight().playerHold() == Hold::None;
            }
            check(stood && !sim.player().pinned, "from guard, a technical stand-up gets him out", sim.fight().holdPosition());
            upAgain();
            check(sim.player().state() == Player::State::OnFoot, "on his feet again", int(sim.player().state()));
        }

        // Teo on top: pass guard -> half -> side -> mount against a weak grappler.
        {
            using G = FightSystem::GroundPos;
            sim.fight().setStyle(StyleId::Mma);
            id = opponent(StyleId::Street);
            if (id) {
                sim.fight().setFighter(id, StyleId::Street, Temper::Average, 0.2f);
                sim.fight().startGround(id, G::Guard);
                const bool down = until(2.0f, idle, [&] { return sim.fight().teoOnTop(); });
                check(down && sim.fight().teoGround() == G::Guard, "Teo on top, in their guard", int(sim.fight().teoGround()));
                const int passes = stats.passes;
                for (int i = 0; i < 60 * 10 && sim.fight().teoOnTop() && sim.fight().teoGround() != G::Mount; ++i) {
                    SimInput in;
                    in.enterExit = i % 14 == 0;
                    sim.update(in, Simulation::kStep);
                }
                check(sim.fight().teoGround() == G::Mount && stats.passes - passes >= 3, "F, F, F: he passes up to the mount",
                      stats.passes - passes);
            }
            // From the back, a BJJ player's choke finishes.
            sim.fight().setStyle(StyleId::Bjj);
            // (from the back it finishes about 85% of the time against someone untrained: a few goes)
            bool out = false;
            int finished = 0;
            for (int attempt = 0; attempt < 3 && !out; ++attempt) {
                id = opponent(StyleId::Street);
                if (!id)
                    continue;
                sim.fight().setFighter(id, StyleId::Street, Temper::Average, 0.3f);
                sim.fight().startGround(id, G::Back);
                until(2.0f, idle, [&] { return sim.fight().teoOnTop(); });
                const int subs = stats.subsFinished;
                SimInput z;
                z.fight.kick = true;
                sim.update(z, Simulation::kStep);
                run(sim, idle, 3.0f);
                const Pedestrian* q = sim.pedestrians().find(id);
                finished = stats.subsFinished - subs;
                out = stats.subsFinished > subs && q && !q->wounds.conscious();
            }
            check(out, "a rear choke from the back: out", finished);
            // Sat in a black belt's guard doing nothing: swept.
            sim.fight().setStyle(StyleId::Mma);
            // (the street is live: if something else ends the scene first, e.g. a car clipping Teo
            // or the black belt being pulled out of it, start it again with someone else)
            const int swept = stats.sweptTeo;
            bool got = false;
            for (int attempt = 0; attempt < 3 && !got; ++attempt) {
                id = opponent(StyleId::Bjj);
                if (!id)
                    continue;
                sim.fight().setFighter(id, StyleId::Bjj, Temper::Trained, 1.0f);
                sim.fight().startGround(id, G::Guard);
                if (!until(2.0f, idle, [&] { return sim.fight().teoOnTop(); }))
                    continue;
                got = until(20.0f, idle, [&] { return stats.sweptTeo > swept || !sim.fight().teoOnTop(); }) && stats.sweptTeo > swept;
                if (!got)
                    std::printf("    (attempt %d ended unswept: on top %d, Teo state %d)\n", attempt, int(sim.fight().teoOnTop()),
                                int(sim.player().state()));
            }
            check(got && sim.player().state() != Player::State::OnFoot, "idle in a black belt's guard: swept onto his back",
                  stats.sweptTeo - swept);
            sim.fight().setStyle(StyleId::Mma);
        }

        // The beatings above bring police (witnesses call 911 a little after, and the people now
        // sitting in the traffic see more of it): Teo would be cuffed while choked out and released
        // mid-way through the next hold, which ends it. These scenes are about the holds (the
        // chokes and the Muay Thai plum after them), so no police for them.
        sim.setWanted(0);
        sim.servicesEnabled = false;
        // A BJJ black belt sinks a choke; nobody fights it: he's put to sleep.
        id = opponent(StyleId::Bjj);
        if (id && sim.fight().startHold(id, Hold::Choked)) {
            const int outs = stats.teoChokedOut;
            float dark = 0.0f;
            const bool slept = until(16.0f, idle, [&] {
                dark = std::max(dark, sim.fight().blackout());
                return stats.teoChokedOut > outs;
            });
            check(slept && dark > 0.5f, "an unfought choke puts Teo to sleep (the edges go dark)", dark);
            check(sim.player().pinned, "and he lies there a while", sim.player().pinned);
            // Out cold on the street, the police called for the fight can walk up and
            // book him (off to the station, far from anyone to fight): keep them away.
            for (int i = 0; i < 8; ++i) {
                sim.setWanted(0);
                run(sim, idle, 1.0f);
            }
            check(!sim.player().pinned, "then comes round", sim.player().pinned);
        } else {
            check(false, "the black belt gets the choke", 0);
        }
        // Same choke, fought: two hands on the arm, it comes off.
        id = opponent(StyleId::Bjj);
        if (id && sim.fight().startHold(id, Hold::Choked)) {
            const bool on = until(4.0f, idle, [&] { return sim.fight().playerHold() == Hold::Choked; });
            bool pried = false;
            for (int i = 0; i < 60 * 8 && on && !pried; ++i) {
                SimInput in;
                in.fight.guard = true;
                in.fight.strike = i % 4 == 0;
                in.enterExit = i % 4 == 2;
                sim.update(in, Simulation::kStep);
                pried = sim.fight().playerHold() == Hold::Mounted || sim.fight().playerHold() == Hold::None;
            }
            check(pried, "fighting the hands: he pries the choke off", sim.fight().chokeDepth());
        } else {
            check(false, "the black belt gets the choke again", 0);
        }

        // Nobody told them to: a Muay Thai fighter clinches for knees on his own.
        // (the street can end a try first: a car, someone else's fight, Teo stood on a ledge)
        {
            const int before = stats.clinchesOnTeo;
            bool tiedUp = false;
            // (he reaches for it on about 1 in 16 of his choices, so it can take him a while)
            for (int attempt = 0; attempt < 5 && !tiedUp; ++attempt) {
                upAgain();
                onTheStreet(sim);
                id = opponent(StyleId::MuayThai);
                if (!id)
                    continue;
                tiedUp = until(25.0f, idle, [&] {
                    const Pedestrian* q = sim.pedestrians().find(id);
                    return stats.clinchesOnTeo > before || !q || !q->inFight;
                }) && stats.clinchesOnTeo > before;
            }
            check(tiedUp, "a Muay Thai fighter grabs the plum by himself", stats.clinchesOnTeo - before);
        }
        calmFights(sim);
        sim.setWanted(0);
        upAgain();
        sim.godMode = false;
        sim.servicesEnabled = false; // (back to the closed set)
        run(sim, idle, 2.0f);
    }

    // --- Taking a knife off someone (hold F up close) ---
    {
        sim.godMode = true;
        sim.dropPlayerAt(sim.player().feet().x - 30.0f, sim.player().feet().z + 25.0f, sim.player().yaw());
        run(sim, idle, 2.0f);
        bool took = false;
        for (int attempt = 0; attempt < 4 && !took; ++attempt) {
            Pedestrian* p = standInFront(sim, 0.9f);
            if (!p)
                break;
            sim.fight().engage(*p, 0, true, true); // squaring up (not swinging yet)
            p->carried = uint8_t(combat::WeaponId::Knife);
            run(sim, idle, 0.1f);
            for (int i = 0; i < 30; ++i) {
                SimInput in;
                in.enterExit = i == 0;
                in.enterHeld = true;
                sim.update(in, Simulation::kStep);
            }
            run(sim, idle, 0.5f);
            took = sim.combat().owned(combat::WeaponId::Knife);
        }
        check(took, "hold F on someone with a knife: it's yours", took);
    }

    // --- A gun in their hand: redirect, control, attack, take (RCAT), and it can go off ---
    {
        sim.godMode = true;
        sim.setWanted(0);
        sim.servicesEnabled = false; // (gunfire brings police; this scene is about the hands)
        const auto& stats = sim.fight().stats();
        // (the scenes above can leave Teo up on a roof: people put next to him there drop to the street)
        onTheStreet(sim);
        // Down there he may be standing in the road: no traffic through this and the next scene
        // (a car knocking him flat ends the struggle, or knocks the gun out of his hand).
        sim.trafficEnabled = false;
        std::vector<uint32_t> armed; // (everyone handed a pistol here gives it up after)
        auto gunman = [&](int rounds) -> Pedestrian* {
            calmFights(sim);
            sim.combat().take(combat::WeaponId::Pistol);
            run(sim, idle, 0.5f);
            Pedestrian* p = standInFront(sim, 0.9f);
            if (!p)
                return nullptr;
            sim.fight().engage(*p, 0, true, true);
            sim.fight().setFighter(p->id, StyleId::Street, Temper::Hothead, 0.5f);
            p->carried = uint8_t(combat::WeaponId::Pistol);
            p->carriedRounds = rounds;
            armed.push_back(p->id);
            // Bare hands (the knife from the scene before stays in his pocket), nobody else in reach.
            sim.combat().select(combat::WeaponId::Fists);
            clearAround(sim, p->id, 4.0f);
            run(sim, idle, 0.1f);
            return p;
        };
        auto grab = [&]() {
            for (int i = 0; i < 24; ++i) {
                SimInput in;
                in.enterExit = i == 0;
                in.enterHeld = true;
                sim.update(in, Simulation::kStep);
            }
        };
        int struggles = stats.gunStruggles;
        bool took = false;
        for (int attempt = 0; attempt < 3 && !took; ++attempt) {
            // (an empty gun: a round going off here is reported to 911 a little later, and the stars
            // and units that brings tear through the scenes after this one)
            Pedestrian* g = gunman(0);
            if (!g)
                break;
            grab();
            const bool started = stats.gunStruggles > struggles;
            struggles = stats.gunStruggles;
            for (int i = 0; started && i < 60 * 2; ++i) {
                SimInput in;
                in.fight.strike = i % 4 == 0;
                in.fight.kick = i % 12 == 6;
                sim.update(in, Simulation::kStep);
            }
            run(sim, idle, 0.3f);
            took = started && sim.combat().owned(combat::WeaponId::Pistol);
        }
        check(stats.gunStruggles > 0, "hold F on someone with a pistol: both hands on it, a struggle", stats.gunStruggles);
        check(took && stats.gunsTaken > 0, "control it, knee them, strip it: the pistol's his", stats.gunsTaken);
        bool kept = false;
        for (int attempt = 0; attempt < 3 && !kept; ++attempt) {
            Pedestrian* p = gunman(0);
            if (!p)
                break;
            const uint32_t id = p->id;
            const int before = stats.gunStruggles;
            grab();
            if (stats.gunStruggles == before)
                continue;
            run(sim, idle, 2.2f);
            const Pedestrian* q = sim.pedestrians().find(id);
            kept = !sim.combat().owned(combat::WeaponId::Pistol) && q && q->carried == uint8_t(combat::WeaponId::Pistol);
        }
        check(kept, "grab it and then do nothing: they tear it back", kept);
        calmFights(sim);
        sim.combat().take(combat::WeaponId::Pistol);
        // The gunmen who tore theirs back would otherwise be the next scenes' brawlers, with a gun
        // already in hand (and anyone grabbed in them a gun to struggle for, not a body to slam).
        for (uint32_t id : armed)
            if (Pedestrian* q = sim.pedestrians().find(id))
                q->carried = 0;
        sim.fight().clearPickups();
        // (he stays down on the street: people put next to him on that roof drop off it)
        run(sim, idle, 1.0f);
        sim.servicesEnabled = false; // (back to the closed set)
        sim.godMode = false;
    }

    // --- Your gun wrestled away ---
    {
        // (about the hands, like the scene before: no units turning up, no knock-downs ending it)
        sim.setWanted(0);
        sim.servicesEnabled = false;
        sim.godMode = true;
        sim.combat().give(combat::WeaponId::Pistol, 30);
        sim.combat().select(combat::WeaponId::Pistol);
        run(sim, idle, 1.0f);
        bool lost = false, struggled = false;
        for (int attempt = 0; attempt < 6 && !(lost && struggled); ++attempt) {
            // (only a gun lost to a grab counts: the live street can knock it out of his hand too)
            if (!sim.combat().owned(combat::WeaponId::Pistol)) {
                sim.combat().give(combat::WeaponId::Pistol, 30);
                sim.combat().select(combat::WeaponId::Pistol);
                run(sim, idle, 0.5f);
            }
            lost = struggled = false;
            Pedestrian* p = standInFront(sim, 1.0f, 0, true);
            if (!p)
                break;
            sim.fight().engage(*p, 0, true, false);
            for (int i = 0; i < 60 * 8 && !lost; ++i) {
                sim.update(idle, Simulation::kStep);
                struggled = struggled || sim.fight().struggle() >= 0.0f;
                lost = !sim.combat().owned(combat::WeaponId::Pistol);
            }
        }
        check(struggled, "a brawler up close grabs for the gun in your hand", struggled);
        check(lost, "and without a fight for it (mash), it's gone", lost);
        sim.godMode = false;
        sim.servicesEnabled = false; // (back to the closed set)
        sim.trafficEnabled = false; // (back to the closed set)
        run(sim, idle, 3.0f);
    }

    // --- A held person slammed into a car ---
    {
        // Bare hands (if the gun was kept, F would not grab), and well away from the last fight.
        // The brawler who took the pistol is let go and guns lying about are picked up, so
        // a dropped pistol going off (an 18% chance) can't break up the grab.
        calmFights(sim);
        sim.combat().select(combat::WeaponId::Fists);
        sim.combat().take(combat::WeaponId::Pistol);
        sim.dropPlayerAt(sim.player().feet().x + 40.0f, sim.player().feet().z + 40.0f, sim.player().yaw());
        run(sim, idle, 2.0f);
        // The test used to take the nearest parked car and the nearest passer-by. Which ones those are
        // turns on everything else in the sim (on Windows, with boats batch 1, the slam stopped landing),
        // so it now brings its own car and its own stranger to fixed spots. What the old pick would have
        // been is still logged, in case the luck wasn't the whole story.
        {
            const Car* old = nullptr;
            float oldD = 1e9f;
            for (const auto& c : sim.cars().cars()) {
                const float d = glm::length(c->current.position - sim.player().feet());
                if (d < oldD && glm::length(c->vehicle->state().velocity) < 0.5f) {
                    oldD = d;
                    old = c.get();
                }
            }
            const Pedestrian* who = nullptr;
            float whoD = 1e9f;
            for (const auto& pp : sim.pedestrians().people()) {
                const Pedestrian& q = *pp;
                if (q.role != Pedestrian::Role::Civilian || q.stationed || q.hidden || q.inFight || q.state != Pedestrian::State::Walking ||
                    q.wounds.hurt())
                    continue;
                const float d = glm::length(q.position - sim.player().feet());
                if (d < whoD) {
                    whoD = d;
                    who = &q;
                }
            }
            std::printf("    (the old pick: car %u model %d %.1f m off; person %u %.1f m off)\n", old ? old->id : 0u, old ? old->model : -1,
                        old ? oldD : -1.0f, who ? who->id : 0u, who ? whoD : -1.0f);
        }
        const glm::vec3 here = sim.player().feet();
        Car* car = sim.spawnCar(0, 7u, here + glm::vec3(8.0f, 0.0f, 0.0f), 0.0f);
        check(car != nullptr, "a parked car of the test's own", car ? 1.0 : 0.0);
        if (car) {
            run(sim, idle, 1.0f); // (settled on its wheels)
            const glm::vec3 side = car->current.rotation * glm::vec3(1, 0, 0);
            const glm::vec3 c = car->current.position;
            const glm::vec3 pedAt = c + side * 1.7f;
            const glm::vec3 meAt = c + side * 2.35f;
            const float face = std::atan2(-side.x, -side.z);
            sim.dropPlayerAt(meAt.x, meAt.z, face, c.y + 3.0f);
            run(sim, idle, 0.5f);
            const int dentsBefore = int(car->dents.size());
            // A stranger of the test's own (no one the census knows), between Teo and the car, facing him.
            Pedestrian& own = sim.pedestrians().spawnResident(sim.world(), 0, 3, {pedAt.x, pedAt.z}, face + 3.14159265f, false);
            own.position = sim.player().feet() + glm::vec3(std::sin(face), 0.0f, std::cos(face)) * 0.75f;
            own.position.y = sim.player().feet().y;
            own.state = Pedestrian::State::Idle;
            own.stateTime = 0.0f;
            const uint32_t id = own.id;
            run(sim, idle, 0.1f);
            check(!sim.fight().prompt().empty() && sim.fight().takesGrabKey(), "someone to slam: the grab prompt is up", 0);
            for (int i = 0; i < 30; ++i) {
                SimInput in;
                in.enterExit = i == 0;
                in.enterHeld = true;
                sim.update(in, Simulation::kStep);
            }
            const std::string prompt = sim.fight().prompt();
            std::printf("    prompt: %s\n", prompt.c_str());
            SimInput f;
            f.enterExit = true;
            sim.update(f, Simulation::kStep);
            float hit = 0.0f;
            glm::vec3 last = sim.pedestrians().find(id) ? sim.pedestrians().find(id)->position : glm::vec3(0.0f);
            for (int i = 0; i < int(2.0f / Simulation::kStep); ++i) {
                sim.update(idle, Simulation::kStep);
                if (const Pedestrian* q = sim.pedestrians().find(id)) {
                    hit = std::max(hit, glm::length(q->position - last) / Simulation::kStep);
                    last = q->position;
                }
            }
            Pedestrian* q = sim.pedestrians().find(id);
            std::printf("    slammed at up to %.1f m/s, %.2f m from the car's side\n", hit, q ? glm::length(q->position - (c + side * 0.9f)) : -1.0f);
            check(q && !q->wounds.conscious(), "slammed into the car: out cold", q ? q->wounds.consciousness : -1.0);
            check(int(car->dents.size()) > dentsBefore, "and the car has a dent", double(car->dents.size()));
        }
    }

    // --- Strangers fight; a crowd watches ---
    {
        sim.godMode = false;
        sim.setWanted(0); // the car slam earlier brings police; gunfire would scatter the fighters
        sim.dropPlayerAt(sim.player().feet().x + 70.0f, sim.player().feet().z - 50.0f, sim.player().yaw());
        run(sim, idle, 8.0f);
        std::set<uint32_t> wasFighting;
        for (const auto& p : sim.pedestrians().people())
            if (p->inFight)
                wasFighting.insert(p->id);
        bool started = false;
        for (int i = 0; i < 10 && !started; ++i) {
            started = sim.startStreetFight();
            if (!started)
                run(sim, idle, 2.0f);
        }
        check(started, "two strangers start a street fight", started);
        std::vector<uint32_t> pair;
        for (const auto& p : sim.pedestrians().people())
            if (p->inFight && !wasFighting.count(p->id))
                pair.push_back(p->id);
        int watching = 0, hurt = 0;
        for (int i = 0; i < 60 * 25; ++i) {
            sim.update(idle, Simulation::kStep);
            if (i % 60 == 0) {
                int w = 0;
                for (const auto& p : sim.pedestrians().people())
                    w += p->state == Pedestrian::State::Watching ? 1 : 0;
                watching = std::max(watching, w);
            }
        }
        for (uint32_t id : pair)
            if (const Pedestrian* q = sim.pedestrians().find(id))
                hurt += q->wounds.hurt() ? 1 : 0;
        check(hurt > 0, "they land blows on each other", hurt);
        if (hurt == 0)
            for (uint32_t id : pair)
                if (const Pedestrian* q = sim.pedestrians().find(id))
                    std::printf("    (fighter %u: state %d, in the fight %d, temper %d, %zu wounds)\n", id, int(q->state), int(q->inFight),
                                int(sim.fight().temper(*q)), q->wounds.wounds.size());
        check(watching > 0, "people stop to watch (and film)", watching);
    }

    // --- A weapon out: tough guys close by go for it, everyone else runs ---
    {
        glm::vec3 feet = sim.player().feet();
        Pedestrian *tough = nullptr, *coward = nullptr;
        // (who's walking about changes from second to second: give the street a few looks)
        for (int look = 0; look < 10 && !(tough && coward); ++look) {
            if (look == 5) {
                // (nobody like that on this block: try the next one over)
                sim.dropPlayerAt(feet.x + 70.0f, feet.z + 30.0f, sim.player().yaw());
                onTheStreet(sim);
                feet = sim.player().feet();
            }
            if (look > 0)
                run(sim, idle, 1.0f);
            tough = coward = nullptr;
            for (auto& pp : sim.pedestrians().people()) {
                Pedestrian& p = *pp;
                if (p.role != Pedestrian::Role::Civilian || p.stationed || p.hidden || p.inFight || p.state != Pedestrian::State::Walking)
                    continue;
                const Temper t = sim.fight().temper(p);
                if (!tough && t == Temper::Trained)
                    tough = &p;
                if (!coward && t == Temper::Coward)
                    coward = &p;
            }
        }
        check(tough && coward, "a trained fighter and a coward about", tough && coward);
        if (tough && coward) {
            tough->position = feet + glm::vec3(4.0f, 0.0f, 0.0f);
            coward->position = feet + glm::vec3(-4.0f, 0.0f, 0.0f);
            check(!sim.fight().tryDisarm(*tough, feet, true, true), "aimed at, even a tough guy doesn't rush you", 0);
            check(!sim.fight().tryDisarm(*coward, feet, false, true), "a coward never goes for your gun", 0);
            tough->position = feet + glm::vec3(30.0f, 0.0f, 0.0f);
            check(!sim.fight().tryDisarm(*tough, feet, false, true), "nor does anyone 30 m off", 0);
            tough->position = feet + glm::vec3(4.0f, 0.0f, 0.0f);
            const bool went = sim.fight().tryDisarm(*tough, feet, false, true);
            check(went && tough->inFight, "a trained fighter 4 m away goes for the gun", went);
        }
        run(sim, idle, 3.0f);
    }

    // --- Dropped guns go off now and then ---
    {
        calmFights(sim); // (the tough guy who went for the gun above would pick them up)
        int misfires = 0;
        // From head height onto the open pavement Teo's standing on (3 m off to one side could be a
        // kerb, a car roof or a wall, depending on where the scenes before left him).
        onTheStreet(sim);
        // Teo back on his feet first (on the runner the trained fighter above had just knocked him down).
        for (int s = 0; s < 600 && sim.player().state() != Player::State::OnFoot; ++s)
            sim.update(idle, Simulation::kStep);
        // A spot beside him with a clear fall of head height onto something level: the guns must land
        // hard (a misfire needs over 2 m/s), not on a car's bonnet, a bench or Teo's own shoulder.
        const float yaw = sim.player().yaw();
        glm::vec3 at = sim.player().feet() + glm::vec3(std::sin(yaw) * 0.8f, 1.6f, std::cos(yaw) * 0.8f);
        float fall = 0.0f;
        for (int k = 0; k < 16; ++k) {
            const float a = yaw + float(k) * 0.785f, r = k < 8 ? 0.8f : 1.4f;
            const glm::vec3 p = sim.player().feet() + glm::vec3(std::sin(a) * r, 1.6f, std::cos(a) * r);
            const redline::physics::RayHit h = sim.physics().castRay(p, p - glm::vec3(0.0f, 3.0f, 0.0f), true);
            const float drop = h.hit ? p.y - h.point.y : 0.0f;
            if (h.hit && h.normal.y > 0.9f && drop > fall) {
                fall = drop;
                at = p;
                if (drop > 1.4f)
                    break;
            }
        }
        std::printf("    (dropped from %.2f m)\n", double(fall));
        auto dropMany = [&](int safe) {
            int n = 0;
            for (int i = 0; i < 40; ++i) {
                sim.fight().clearPickups();
                sim.fight().dropWeapon(uint8_t(combat::WeaponId::Pistol), 10, at + glm::vec3(0.0f, 0.0f, float(i % 4) * 0.1f),
                                       glm::vec3(0.0f, -1.0f, 0.0f), safe);
                for (int s = 0; s < 60; ++s) {
                    sim.update(idle, Simulation::kStep);
                    for (const std::string& m : sim.takeMessages())
                        n += m.find("went off") != std::string::npos ? 1 : 0;
                }
            }
            return n;
        };
        misfires = dropMany(0);
        check(misfires > 0 && misfires < 20, "some old pistols without a drop safety go off (of 40)", misfires);
        const int safeShots = dropMany(1);
        check(safeShots <= 1, "modern drop-safe ones almost never do (of 40)", safeShots);
    }

    std::printf("    (%zu weapons lying around)\n", sim.fight().pickups().size());

    // --- And once on the live street: traffic, police and all ---
    // (everything above runs in the arena; this is the one scene that still meets the real city, so
    // a problem only the street brings, cars or units barging through a fight, still shows)
    {
        calmFights(sim);
        g_haveArena = false;
        sim.trafficEnabled = true;
        sim.servicesEnabled = true;
        run(sim, idle, 4.0f);
        bool landed = false;
        uint32_t skip = 0;
        for (int attempt = 0; attempt < 3 && !landed; ++attempt) {
            calmFights(sim);
            Pedestrian* p = standInFront(sim, 0.95f, skip);
            if (!p)
                break;
            const uint32_t id = p->id;
            skip = id;
            for (int i = 0; i < 6; ++i) {
                SimInput in;
                in.fight.strike = true;
                sim.update(in, Simulation::kStep);
                run(sim, idle, 0.3f);
            }
            const Pedestrian* q = sim.pedestrians().find(id);
            landed = q && q->wounds.hurt() && q->hurtByPlayer;
        }
        check(landed, "on a live street, with traffic and police about, punches still land", landed);
        sim.trafficEnabled = false;
        sim.servicesEnabled = false;
    }
    return g_failures == 0 ? 0 : 1;
}
