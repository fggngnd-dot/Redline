#pragma once
// Everyday life on the streets: the things people do when they aren't just
// walking somewhere. Each activity is one or more motion-capture clips (CMU
// takes retargeted by tools/mocap, see clips.py), what the person holds while
// doing it, and how it combines with walking:
//
//   * standing activities play the whole body (sweeping, arguing, a busker's
//     drumming), with a per-person speed, start time and, for most, a
//     left-handed (mirrored) version;
//   * hand activities (phone, coffee, smoking, eating) can also be layered on
//     top of any walk: the clip drives the arms and head, the walk the rest;
//   * seated ones sit on a bench, a stoop or the ground: the pelvis is moved
//     to the seat's height.
//
// Pure animation: who does what, where and when is decided in Ambient.h.

#include "Motion.h"

#include <redline/physics/Humanoid.h>

#include <cstdint>

namespace sandbox::motion {

// Something held in the hands (drawn by AmbientView).
enum class Prop : uint8_t {
    None,
    Phone,
    Cup,         // a paper coffee cup with a lid
    Can,         // a soda can
    Bottle,      // a water bottle
    BeerBag,     // a tall can in a brown paper bag
    Sandwich,
    FoodBox,     // a takeout box (eating with the other hand)
    Cigarette,
    Broom,
    Mop,
    Squeegee,    // window washer
    Rake,
    Hammer,
    Violin,      // and its bow, in the other hand
    DrumSticks,  // and a drum on a stand in front
    Frisbee,
    Football,
    TrafficWand, // an orange wand for directing traffic
    ShoppingBag, // hanging from a hand
    Box,         // a cardboard box held in front in both hands
    Suitcase,
    Umbrella,    // held up over the head in the rain
    // Street food from the city's vendors (city/StreetVendors.cpp), and their wares.
    Paleta,      // a fruit popsicle on a stick
    Elote,       // a foam cup of esquites (or corn on a stick)
    HotDog,      // in a bun, dragged through the garden
    IceCream,    // an ice cream bar or a sno-cone
    Magazine,    // a StreetWiser held up for sale
    // TV news crews (city/NewsCrews.cpp).
    Microphone,  // a reporter's hand mic with the station's flag on it
    NewsCamera,  // a shoulder-mount news camera (carried by its top handle, or up on the shoulder)
    StopPaddle,  // a school crossing guard's hand-held STOP sign
    Hoe,         // a garden hoe, stood on its end; swung with Activity::Rake (springfield/DatedEvents.cpp)
    Count
};

enum class Activity : uint8_t {
    None,
    // In the hands: can be done standing, sitting or walking.
    PhoneText, PhoneCall, Coffee, Soda, Water, Beer, Sandwich, Eat, Smoke,
    // Standing about.
    Talk, Listen, Argue, Laugh, Wave, Stretch, Exercise, Wait,
    // Sitting (a bench or a stoop; SitGround on the grass or a kerb).
    Sit, SitTalk, SitGround,
    // Working.
    Sweep, Mop, WashWindow, Rake, Hammer, DirectTraffic,
    // Busking and playing.
    Violin, Drums, Dance, Frisbee, Catch,
    // Street food (city/StreetVendors.cpp) and selling the StreetWiser.
    EatPaleta, EatElote, EatHotDog, EatIceCream, SellMagazine,
    // TV news (city/NewsCrews.cpp): a reporter on the air, a photographer shooting on the shoulder.
    ReportLive, ShootVideo,
    // A school crossing guard at a corner, STOP paddle in hand (never in the road's
    // signal poles: Ambient.cpp keeps them by the crosswalk, clear of the corner).
    CrossingGuard,
    Count
};

struct ActivityInfo {
    const char* name;
    const char* clips[3]; // variants (picked by seed); null-terminated if fewer
    Prop prop = Prop::None;
    bool walkable = false; // can be layered onto a walk (hands only)
    bool seated = false;
    bool mirrorable = true; // a left-handed version is fine
};
const ActivityInfo& activityInfo(Activity a);
const char* activityName(Activity a);

// Left-handed (mirrored) for this person? Most people are right-handed; the
// symmetric whole-body things are mirrored half the time for variety.
bool mirrored(Activity a, uint32_t seed);

// The whole-body pose `time` seconds into the activity. False if its clips
// aren't there (no assets): the caller keeps whatever pose it had.
bool activityPose(Activity a, float time, uint32_t seed, redline::physics::HumanoidPose& out);

// The activity's arms and head layered onto `base` (a walk or an idle):
// `weight` 0..1 fades it in and out. False if there's no clip.
bool layerActivity(Activity a, float time, uint32_t seed, redline::physics::HumanoidPose& base, float weight);

// For seated activities: moves the pelvis so the person sits on a seat whose
// top is `seatHeight` metres above their feet. `scale`: their height / 1.78 m.
void sitAt(Activity a, uint32_t seed, float seatHeight, float scale, redline::physics::HumanoidPose& pose);

// Getting down onto a seat and up again (0..1 through each), for a person
// whose seated pose is `seated`. False without clips.
bool sitDownPose(float t01, redline::physics::HumanoidPose& out);
bool standUpPose(float t01, redline::physics::HumanoidPose& out);
float sitDownSeconds();
float standUpSeconds();

// Left <-> right: swaps the limbs and reflects every rotation (x -> -x).
void mirrorPose(redline::physics::HumanoidPose& pose);

// Turns the head (and a little of the chest) by `yaw` radians (+ = to their
// left) and `pitch` (+ = down), blended in by `weight`. Glancing at someone.
void lookAt(redline::physics::HumanoidPose& pose, float yaw, float pitch, float weight);
// Caps how far the head turns from the chest (all layers added up): never thrown back at the sky.
void limitNeck(redline::physics::HumanoidPose& pose);

// A walking pace (m/s) that suits a style of walk (its clip's own speed), or 0.
float gaitPace(Gait g);

} // namespace sandbox::motion
