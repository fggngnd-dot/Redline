#pragma once
// What people do at a casino table, as moves a table can ask for: guests leaning on the
// rail, holding and stacking chips, placing a bet, throwing the dice, watching, cheering
// and groaning; seated players handling their cards and chips; dealers dealing, paying
// out, sweeping chips and spinning the roulette wheel.
//
// A move is worked out in the person's own space (feet at the origin, facing +z, metres),
// from where the table's things are for them (CasinoSpot). casinoMove() says where the
// hands go, which grip each makes, what they look at, how far they lean, and where the
// things they handle are (CasinoProps: chips, a card, the dice, the ball), so the table
// can draw those in their hands. applyCasinoFrame() lays it over the body's pose (standing,
// or a seated pose) with two-bone reaches, for street people and Teo alike: the same
// 14-bone pose drives both, and the grips (anim/Skeleton.h) curl Teo's and the street
// people's own fingers.
//
//   CasinoSpot spot = ...;                         // the table, as this person sees it
//   CasinoBody body = casinoBody(pose, rig);        // where their shoulders are now
//   CasinoFrame f = casinoMove(CasinoMove::PlaceBet, spot, body, t, seed);
//   applyCasinoFrame(pose, f, rig, blend);          // the pose hook
//   hands.left = gripPose(f.grip[0], Side::Left);   // fingers; f.props: what to draw
//
// REDLINE_LINEUP_MOTION=casino:<move>[:<seconds>] shows a lineup doing one (CrowdMeshes).

#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstdint>

namespace sandbox::motion {

enum class CasinoMove : uint8_t {
    // Guests standing at a table (craps, roulette, a crowded blackjack table).
    RailLean,    // forearms on the rail, hands loosely together, weight shifting (loops)
    HoldChips,   // a short stack in the right hand, thumb riffling it; left forearm on the rail (loops)
    StackChips,  // chips moved one by one from one stack to the other at their spot (loops)
    PlaceBet,    // a stack reached out and set on the bet spot, the hand back (once)
    ThrowDice,   // dice shaken in a loose fist, thrown down the table at the far wall (once)
    Watch,       // hands on the rail, following the dice, the ball or the cards (loops)
    Cheer,       // a win: fists up, a pump, leaning back (once)
    Groan,       // a loss: a hand to the forehead, sagging over the rail (once)
    // Seated players (blackjack, poker).
    SeatedChips, // forearms on the felt, the right hand riffling chips at their stack (loops)
    HoldCards,   // poker: both hands cupping two cards low over the felt, peeking at the corners (loops)
    SignalHit,   // blackjack: two taps on the felt beside the cards with a finger (once)
    SignalStand, // blackjack: a flat hand waved over the cards (once)
    // Dealers.
    DealerIdle,  // hands resting on the felt's edge, an eye on the table (loops)
    Deal,        // a card slid from the shoe to `target` (once, about a second a card)
    PayOut,      // a stack from the rack set down beside the bet at `target` (once)
    Sweep,       // a losing bet swept back from `target` to the rack with a flat hand (once)
    SpinWheel,   // the roulette wheel turned by its spindle, then the ball launched round the rim (once)
    ClearHands,  // a clap, then both palms shown to the cameras overhead (once: leaving the table)
    Count
};
const char* casinoMoveName(CasinoMove m);
// Looks a move up by its name ("place_bet" or "PlaceBet"); Count if there's none.
CasinoMove casinoMoveNamed(const char* name);
// How long one go of a move takes (seconds). A looping move gives the length of one cycle.
float casinoMoveSeconds(CasinoMove m);
bool casinoMoveLoops(CasinoMove m);
bool casinoMoveSeated(CasinoMove m); // a seated player's move (the body under it is a seated pose)

// Where the table's things are for this person, in their own space (feet at the origin, facing +z).
struct CasinoSpot {
    float feltY = 0.76f;     // the playing surface's height
    float edgeZ = 0.32f;     // how far ahead the table's near edge (the rail, or the felt's edge) is
    float railY = 0.0f;      // a padded rail's top (craps), 0: no rail, forearms go on the felt's edge
    glm::vec3 chips{0.12f, 0.0f, 0.42f};  // their own chips (dealer: the chip rack); y ignored, on the felt
    glm::vec3 bet{0.0f, 0.0f, 0.62f};     // their bet spot (dealer: unused)
    glm::vec3 cards{-0.04f, 0.0f, 0.55f}; // their cards (dealer: the shoe)
    glm::vec3 target{0.0f, 0.0f, 2.4f};   // where it goes: the far wall for dice, a player's spot for a dealer,
                                          // the wheel's centre for SpinWheel, what they Watch
    float wheelRadius = 0.40f;            // SpinWheel: the bowl's rim
};

// Where the person's own body is (from their pose now): what moves near the body work from.
struct CasinoBody {
    glm::vec3 shoulder[2]{{-0.19f, 1.44f, 0.0f}, {0.19f, 1.44f, 0.0f}}; // 0 left, 1 right
    glm::vec3 chest{0.0f, 1.30f, 0.05f};
    glm::vec3 head{0.0f, 1.62f, 0.02f};
    float scale = 1.0f; // rig height / 1.78
};
CasinoBody casinoBody(const redline::physics::HumanoidPose& pose, const redline::physics::HumanoidRig& rig);

// What a table draws in their hands, in the same space.
struct CasinoProps {
    int chipsHeld[2] = {0, 0};     // chips in each hand (a stack, bottom at chipsAt, standing up)
    glm::vec3 chipsAt[2]{};
    int chipsSet = 0;              // chips just put down (PlaceBet, PayOut) and where
    glm::vec3 chipsSetAt{};
    bool card = false;             // a card in play (Deal, HoldCards: two, side by side)
    glm::vec3 cardAt{};
    glm::quat cardRot{1, 0, 0, 0}; // face down flat = identity (long side along z)
    bool cardFaceUp = false;
    int dice = 0;                  // dice to draw (in hand while shaking, then in the air, then lying)
    glm::vec3 diceAt[2]{};
    glm::quat diceRot[2]{{1, 0, 0, 0}, {1, 0, 0, 0}};
    bool ball = false;             // the roulette ball, from the dealer's fingers onto the rim
    glm::vec3 ballAt{};
    float wheelPush = 0.0f;        // SpinWheel: radians per second the hand gives the wheel this moment
    float released = -1.0f;        // seconds into the move when the thing left the hand (-1: not yet)
};

// One moment of a move.
struct CasinoFrame {
    glm::vec3 hand[2]{};          // where each palm goes (0 left, 1 right)
    float handOn[2] = {0.0f, 0.0f}; // 0: the arm as the body had it .. 1: at hand[]
    float palmDown[2] = {0.0f, 0.0f}; // forearm roll: 0 thumbs up, 1 palm flat on the felt, -1 palm up
    redline::anim::Grip grip[2]{redline::anim::Grip::Relaxed, redline::anim::Grip::Relaxed};
    glm::vec3 look{0.0f, 0.8f, 1.0f};
    float lookOn = 0.0f;
    float lean = 0.0f;            // forward over the table from the waist, radians (negative: back)
    float sway = 0.0f;            // weight from foot to foot (hips across, metres)
    CasinoProps props;
};

// The move `m`, `t` seconds in (looping moves wrap; once-moves hold their last moment). `seed`
// keeps two people at one table from moving in step.
CasinoFrame casinoMove(CasinoMove m, const CasinoSpot& spot, const CasinoBody& body, float t, uint32_t seed = 0);

// Lays the frame over `pose` (local rotations, facing +z, feet at the origin), `blend` 0..1
// easing it in when they take their place.
void applyCasinoFrame(redline::physics::HumanoidPose& pose, const CasinoFrame& f, const redline::physics::HumanoidRig& rig,
                      float blend = 1.0f);

} // namespace sandbox::motion
