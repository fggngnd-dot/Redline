#pragma once
// The body's damage model: where a person (or the player) is hurt, how
// badly, and what it does to them. Shared by everything that hurts people
// (bullets, pellets, blades, bats, cars, blasts) and everything that reads
// it: the pedestrians' reactions (stagger, clutch, limp, crawl, collapse),
// the gore drawing (wounds, stains, sprays, pools, severed limbs), the
// paramedics (who treat the bleeding), the police (scene severity) and the
// body/health system (player injuries).
//
// A wound sits on one of the 14 skeleton bones, at a point in that bone's
// own frame. In the rest pose every bone's rotation is the identity (see
// redline/physics/Humanoid.h), so a bone-frame point is also an offset from
// that bone's joint in the standing, arms-at-the-sides model: +X is the
// person's left, +Y up, +Z the way they face.
//
// Blood is in millilitres: an adult has about 5 litres. Losing about a
// third knocks them out, a bit under half kills them. Only a truly fatal
// hit kills at once (the brain, a crushed head, a rifle round through the
// heart); everyone else goes down and struggles. Bleeding is paced for the
// game (kBleedPace): a torn femoral artery bleeds out in about a minute and
// a half, a gut shot takes most of an hour, a graze just bleeds a little,
// so paramedics who get there in time can save them.
// Pure simulation: no drawing, no physics.

#include <redline/physics/Humanoid.h>

#include <array>
#include <cstdint>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox::damage {

// Wounds bleed at this fraction of the real rate (see above).
constexpr float kBleedPace = 0.4f;

// What did it.
enum class Cause : uint8_t { Bullet, Pellet, Arrow, Blade, Blunt, Vehicle, Blast, Animal, Fall };

// What it went through.
enum class Organ : uint8_t {
    None,
    Brain,
    Neck,     // the big vessels in the neck
    Heart,
    Lung,
    Liver,
    Gut,
    SpinalCord,
    Pelvis,
    Femoral,  // the big artery in the thigh
    Brachial, // the big artery in the upper arm
    Muscle,
    Bone,
};

enum class WoundKind : uint8_t {
    Graze,        // skin and a little muscle
    Entry,        // a bullet hole, the bullet still inside
    Through,      // in and out (an exit wound on the far side)
    Cut,          // a gash (blade)
    Bruise,       // blunt: no hole
    Fracture,     // a broken bone under the skin
    OpenFracture, // the broken bone through the skin
    Severed,      // the limb below this bone's joint is gone (see BodyDamage::severed)
    Crushed,      // the skull caved in
    Burn,
};

struct Wound {
    int bone = 0;
    glm::vec3 local{0.0f};       // where, in the bone's frame
    glm::vec3 localNormal{0.0f, 0.0f, 1.0f}; // which way the skin faced there
    glm::vec3 exitLocal{0.0f};   // Through: where it came out
    glm::vec3 exitNormal{0.0f, 0.0f, -1.0f};
    WoundKind kind = WoundKind::Entry;
    Organ organ = Organ::Muscle;
    Cause cause = Cause::Bullet;
    float bleed = 0.0f;          // ml per second, right now
    float size = 0.006f;         // radius of the hole or half the gash (metres)
    float time = 0.0f;           // when (BodyDamage::clock)
    float shed = 0.0f;           // ml that came out of this wound so far (the stain grows with it)
    bool treated = false;        // bandaged / tourniquet
    int piece = -1;              // Severed: the bone that came off (the wound sits on its parent)
};

// One hit, as the damage model needs it.
struct HitInput {
    Cause cause = Cause::Bullet;
    // How hard it hits, relative to a 9 mm pistol round (1). A rifle round
    // is ~2.4, a deer rifle ~3.2, one buckshot pellet ~0.35, a bat swing ~1.
    float energy = 1.0f;
    int bone = redline::physics::Chest;
    glm::vec3 local{0.0f};     // where, in the bone's frame
    glm::vec3 direction{0.0f, 0.0f, -1.0f}; // which way it was going, in the bone's frame
    bool allowGore = true;     // may sever limbs and crush heads (the gore setting)
    uint32_t seed = 1;         // for the dice (same hit, same outcome)
    // Tests and staged scenes only: what it goes through, and how they take it, instead of the dice.
    Organ forceOrgan = Organ::None;
    int forceReaction = -1;    // a HitOutcome::Reaction value
};

struct HitOutcome {
    enum class Reaction : uint8_t {
        None,
        Flinch,       // a twitch, keeps going
        Stagger,      // knocked back a step or two, stays up (if they can)
        Collapse,     // legs go / passes out: down, alive
        InstantDeath, // dead before they hit the ground
    };
    Reaction reaction = Reaction::None;
    WoundKind kind = WoundKind::Entry;
    Organ organ = Organ::Muscle;
    bool killed = false;      // dead (now, from this)
    bool exit = false;        // came out the other side: spray behind them
    glm::vec3 exitLocal{0.0f};
    int severedBone = -1;     // this hit took the limb off at this bone's joint
    bool crushedHead = false; // this hit caved the skull in
    bool artery = false;      // a spurting wound
    float bleedAdded = 0.0f;  // ml/s
    float spray = 0.0f;       // 0..1: how much blood flies off it
    // > 0: they stay on their feet for now (adrenaline) and the legs give out
    // this many seconds later (a heart or lung wound catching up with them).
    float collapseIn = 0.0f;
};

// A person's injuries.
struct BodyDamage {
    std::vector<Wound> wounds;
    float bloodVolume = 5000.0f; // ml, healthy
    float blood = 5000.0f;       // ml, now
    float pain = 0.0f;           // 0..1
    float consciousness = 1.0f;  // 0 out cold .. 1 awake
    bool dead = false;
    Organ fatal = Organ::None;   // what killed them
    Cause causeOfDeath = Cause::Bullet;
    float timeOfDeath = 0.0f;
    uint16_t severed = 0;        // bit per bone: cut off at its joint (the bone and everything below it)
    bool headCrushed = false;
    bool paralysed = false;      // legs (spinal cord)
    bool covered = false;        // a sheet over the body (paramedics, after calling it)
    float clock = 0.0f;          // seconds since the first wound
    uint32_t version = 0;        // changes whenever a wound is added or the body changes shape
    // Recent hit energy per bone (decays in ~0.2 s), so a shotgun's pellets add up.
    std::array<float, redline::physics::BoneCount> recent{};
    int headBlows = 0;           // blunt hits to the head
    // A wound that will drop them but hasn't yet: seconds until the legs go
    // (< 0 none). Real gunshot victims mostly don't fall the instant they're
    // hit; they reel, clutch it, run a few steps, then go down.
    float legsGiveIn = -1.0f;
    bool legsGave = false;       // that happened: they can't stand any more

    bool hurt() const { return !wounds.empty() || severed != 0; }
    float bloodLost() const { return bloodVolume - blood; }
    float bleedRate() const;               // ml/s, all wounds
    float bleedRate(int bone) const;
    bool conscious() const { return !dead && consciousness > 0.35f; }
    bool isSevered(int bone) const { return (severed >> bone) & 1u; }
    // The bone or one of its parents is severed (it's on a piece that came off).
    bool detached(int bone) const;
    // How well each leg / arm works: 1 fine .. 0 useless (or gone).
    float legWorks(bool left) const;
    float armWorks(bool left) const;
    bool limping() const { return legWorks(true) < 0.75f || legWorks(false) < 0.75f; }
    bool canStand() const;
    bool canCrawl() const { return conscious() && !paralysed && (armWorks(true) > 0.3f || armWorks(false) > 0.3f); }
    // Where to put a hand: the worst bleeding wound above the legs (-1 = none).
    int clutchWound() const;
    // 0 fine .. 1 dying: one number for the old `injury` field and for sirens.
    float severity() const;
    bool exposedBone() const;

    // Time passes: bleeding, clotting, passing out, bleeding out.
    void step(float dt);
    // Paramedics working on them for `dt` seconds: pressure, packing,
    // tourniquets. The bleeding slows and stops over ~10 s.
    void treat(float dt);
};

HitOutcome applyHit(BodyDamage& body, const HitInput& hit);
// A car (or a fall) hitting them at `speed` m/s; `bone` = the part that took it.
HitOutcome applyImpact(BodyDamage& body, float speed, int bone, const glm::vec3& local, Cause cause, bool allowGore,
                       uint32_t seed);
// A blast: `closeness` 0 (edge of the blast) .. 1 (right on top of it);
// `towards`: from the blast to them, in the pelvis's frame.
HitOutcome applyBlast(BodyDamage& body, float closeness, const glm::vec3& towards, bool allowGore, uint32_t seed);

// The parent bone of a bone (-1 for the pelvis), and whether `bone` is `ancestor` or below it.
int parentBone(int bone);
bool isBelow(int bone, int ancestor);
// May this bone be severed (arms at the shoulder or elbow, legs at the hip or knee, the head)?
bool severable(int bone);

const char* organName(Organ o);
const char* boneName(int bone);   // "left thigh", "head"...
const char* woundName(WoundKind k);
// "gunshot wound to the left thigh, femoral artery" (for paramedics and the police).
std::string describe(const Wound& w);

} // namespace sandbox::damage
