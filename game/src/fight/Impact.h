#pragma once
// What a blow does to a body: how hard it lands, and what that does to the
// head, the liver, the legs, the arms and the balance of whoever takes it.
//
// The numbers come from real measurements (the plan doc's "What real fighting
// and real bodies say"):
//   * force plate, elite amateur boxers: jab 1,645 N, cross 2,425 N, lead hook
//     2,524 N, rear hook 2,624 N (Finlay et al. 2023);
//   * Olympic straight punches into a crash-test head: fist at 9.1 m/s, 3,427 N,
//     effective mass 2.9 kg, 6,343 rad/s^2 of head rotation (Walilko et al. 2005);
//   * about 6,400 rad/s^2 of head rotation gives a 50% chance of concussion
//     (Rowson et al. 2012).
// So a strike is effective mass x limb speed over a ~7.7 ms contact, plus how
// fast the two bodies were closing; a head shot turns into rotation by how much
// it twists the head (hooks and uppercuts on the jaw most, a jab on the
// forehead least), and a person's chin sets where that rocks, drops or
// switches them off. Body shots under the right ribs fill a liver pool that
// folds people a beat later; kicks to the thigh and calf fill a leg pool that
// makes them limp and then buckle.
//
// Pure functions and plain data: fight/FightSystem.h owns one FightBody per
// fighter and calls these.

#include "fight/Styles.h"

#include <cstdint>

namespace sandbox::fight {

// How one move delivers force (separate from MoveInfo so the timing table stays readable).
struct MoveBody {
    float mass = 1.5f;      // kg of effective mass behind it (hips turned, back foot down)
    float speed = 8.0f;     // m/s of the fist, foot, knee or elbow at contact
    float twist = 1.0f;     // how much of a head blow spins the head (jab .7, cross 1, hook 1.4)
    float tell = 0.5f;      // 0..1 of the windup that shows (a shoulder dips, the hips load)
    bool liver = false;     // can dig under the right ribs (body hooks, knees, round kicks)
    bool breath = false;    // straight into the solar plexus (teeps, front kicks): winds them
    bool straight = false;  // comes down the middle (slips beat it)
    bool looping = false;   // comes round the side (hooks, round kicks: a duck beats it)
    bool rising = false;    // comes up from below (uppercuts, knees: a duck walks into it)
    float balanceHit = 0.0f; // extra balance it takes when it lands (teeps, push kicks, sweeps)
};
const MoveBody& moveBody(MoveId id);

// The state of a fighter's body during (and, for some of it, after) a fight.
struct FightBody {
    float balance = 100.0f;   // 0..100: under 35 the guard drops and steps shorten; 0 they stumble
    float gas = 100.0f;       // 0..100: the tank; stamina can't refill past it, and it only comes back between fights
    float chin = 1.0f;        // how much head rotation they take before going: .7 glass .. 1.5 iron
    float chinWear = 0.0f;    // 0..1: every rock this fight lowers the chin
    float concussion = 0.0f;  // 0..1: lingers after the fight (blurs, slows, lowers the chin)
    float liver = 0.0f;       // pool: folds them past ~1
    float body = 0.0f;        // ribs and gut: slows them, costs breath
    float leg[2] = {0, 0};    // lead (0) and rear (1) leg: limp past ~.5, buckles past 1
    float arm[2] = {0, 0};    // lead and rear forearm (from blocking kicks and bats): a battered arm guards worse
    float rocked = 0.0f;      // seconds left on wobbly legs, hands low
    float foldIn = -1.0f;     // seconds until a liver shot folds them (-1: not coming)
    int knockdowns = 0;       // this fight
    float lastHit = -100.0f;  // time of the last clean blow taken
    // Damage that outlasts the fight (heals over game hours and days: heal()).
    float swelling[2] = {0, 0}; // round each eye (0 left, 1 right): shut past 1
    float cut[2] = {0, 0};      // a split over each eye: 1 fresh, heals to 0 over about a day
    float bleed[2] = {0, 0};    // seconds of blood still running into that eye
    float nose = 0.0f;          // broken past 1 (weeks): bleeds, breathing through the mouth
    float ribs = 0.0f;          // cracked past 1 (weeks): body shots hurt far more, breath goes
    // 0..1 how well they see out of that side (a shut eye or blood in it).
    float sight(int side) const;
    // Treated at the hospital: the swelling down until both eyes open, cuts closed, no bleeding.
    void treatFace();
    // 0..1 how well they breathe (a broken nose, cracked ribs): stamina comes back slower.
    float breathing() const;
    bool noseBroken() const { return nose >= 1.0f; }
    bool ribsCracked() const { return ribs >= 1.0f; }

    // The guard's height and how much of a blow it soaks given arm damage, 0..1.
    float guardQuality() const;
    // 0..1: how well the legs hold them up (1 fresh, .5 limping, 0 buckled).
    float legs() const;
    // Footwork speed multiplier from legs, body and liver.
    float footwork() const;
    // Times its mass behind a strike: off balance or on one bad leg, less gets through.
    float drive() const;
    // Head rotation (rad/s^2) that rocks them; twice it drops them; three times switches them off.
    float rockAt() const;
    // Recover between blows (balance back when the feet are set, pools fade a little).
    void recover(float dt, bool feetSet);
    // A fight ended: the per-fight wear resets, concussion, gas and limb pools carry on.
    void endFight();
    // Out of the fight for a while (game time passes): pools heal.
    void heal(float hours);
};

// What a blow comes in with.
struct StrikeIn {
    MoveId move = MoveId::Jab;
    float power = 1.0f;        // the style's power (punches) or kickPower (kicks, knees)
    float skill = 0.5f;        // 0..1: technique (hips through it, clean contact)
    float attackerDrive = 1.0f;// FightBody::drive() of the attacker
    float closing = 0.0f;      // m/s the two bodies were closing at contact (stepping in, walking into it)
    bool finisher = false, counter = false;
    float clean = 1.0f;        // 0..1: flush (1) or glancing (.4)
};

struct StrikeForce {
    float newtons = 0.0f;      // peak force on the target
    float impulse = 0.0f;      // N·s into the body
    float headRotation = 0.0f; // rad/s^2 if it lands on the head
    float ratio = 1.0f;        // newtons / this move's standing reference (scales the old energy/damage tables)
};

StrikeForce strikeForce(const StrikeIn& in);
// The force of `move` thrown standing, flush, by an average puncher (power 1, skill .5).
float referenceForce(MoveId move);

enum class HeadResult : uint8_t { Nothing, Rocked, FlashKnockdown, Out };

// Where a blow lands, and what defence met it.
struct Landing {
    Target target = Target::Head;
    bool liverSide = false;   // a body shot on the right side of the body (under their ribs)
    int leg = 0;              // leg shots: 0 lead, 1 rear
    float blocked = 0.0f;     // 0 clean .. 1 fully blocked (the guard soaked it)
    int blockingArm = 0;      // which forearm took it
    bool checked = false;     // a leg kick met a raised shin
    int side = 0;             // head shots: which side of their face (0 left, 1 right)
};

struct BlowResult {
    HeadResult head = HeadResult::Nothing;
    bool fold = false;        // a liver shot will fold them (FightBody::foldIn is set)
    bool winded = false;      // solar plexus: breath and balance gone
    bool legBuckles = false;  // the leg gave out: down on one knee
    bool stumble = false;     // balance broke: they stagger, wide open
    float rockedFor = 0.0f;   // seconds
    float staminaLoss = 0.0f;
    float balanceLoss = 0.0f;
    // Lasting damage this blow did.
    bool cutOpened = false;   // a fresh split over the eye
    bool cutReopened = false; // an old one opened again
    bool noseBroke = false;
    bool ribsCracked = false;
    bool eyeShut = false;     // swelled shut with this one
};
// Which side of the face a strike lands on: lead hands and feet land on the other
// person's right (for two orthodox fighters), rear ones on the left; southpaws mirror it.
int faceSide(MoveId move, bool attackerSouthpaw);

// Applies a landed (or blocked) blow to `b`. `now` is the fight clock.
BlowResult takeBlow(FightBody& b, const StrikeIn& in, const StrikeForce& f, const Landing& at, float now);

// The cost to the attacker of throwing it and missing (big swings, spins and jumps pull you off balance).
float whiffBalanceCost(MoveId move);

} // namespace sandbox::fight
