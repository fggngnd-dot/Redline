#include "ShockingEvents.h"

#include "timetravel/Era.h"

#include <algorithm>
#include <array>

namespace sandbox {

namespace {

// Reactions: Ignore, Glance, Watch, Film, Comment, Approach, BackAway, Flee, Point, Faint.
const ShockInfo kShocks[] = {
    {"a nice car", 1, 14.0f, 3.0f, {4, 5, 1, 1.2f, 1.5f, 0, 0, 0},
     {"Nice ride.", "Now that's a car.", "Look at that thing.", nullptr}},
    {"a horn", 1, 18.0f, 2.0f, {5, 4, 0, 0, 1.2f, 0, 0, 0},
     {"Yeah, yeah, we hear you.", "Relax!", "Easy on the horn!", nullptr}},
    {"a siren", 2, 35.0f, 2.5f, {3, 6, 1.5f, 0.3f, 0.4f, 0, 0, 0},
     {"Somebody's having a bad day.", "There they go.", nullptr, nullptr}},
    {"someone running", 2, 5.0f, 1.5f, {3, 5, 0, 0, 1.4f, 0, 1.0f, 0},
     {"Whoa, watch it!", "Where's the fire?", "Hey! Slow down!", nullptr}},
    {"someone lying in the street", 3, 12.0f, 6.0f, {2, 4, 2.5f, 1.2f, 1.2f, 1.5f, 0.6f, 0},
     {"You okay, buddy?", "Is he drunk?", "Somebody check on him.", nullptr}},
    {"a car on the sidewalk", 5, 16.0f, 3.0f, {0, 0.5f, 0.5f, 0.3f, 1.2f, 0, 3.0f, 3.0f},
     {"Hey! This is a sidewalk!", "Are you crazy?!", "Watch out!", nullptr}},
    {"a fight", 4, 26.0f, 5.0f, {1.2f, 2, 4, 2.5f, 1.4f, 0, 0.8f, 0.4f},
     {"Fight! Fight!", "Somebody break it up!", "Oh, he felt that.", "Leave him alone!"}},
    {"a crash", 4, 40.0f, 8.0f, {0.8f, 2.5f, 3.5f, 2.0f, 1.6f, 0.8f, 0.4f, 0},
     {"Oh man, you see that?", "Is everybody okay?", "That's gonna cost him.", nullptr}},
    {"someone hurt", 5, 22.0f, 6.0f, {0.6f, 1.2f, 2.5f, 1.0f, 1.5f, 4.0f, 0.8f, 0},
     {"Call an ambulance!", "Don't move, help's coming.", "Oh no. Oh no.", nullptr}},
    {"a body", 6, 15.0f, 8.0f, {0.4f, 1.0f, 2.0f, 1.0f, 1.6f, 0.4f, 2.2f, 0.6f},
     {"Is he... is he dead?", "Don't look. Just don't look.", "Somebody call somebody!", nullptr}},
    {"a car on fire", 6, 30.0f, 6.0f, {0.4f, 1.0f, 3.0f, 2.5f, 1.4f, 0, 2.5f, 1.0f},
     {"That car's on fire!", "Get back, it could blow!", "Whose car is that?", nullptr}},
    {"a tornado", 9, 900.0f, 20.0f, {0, 0.2f, 0.6f, 1.6f, 0.4f, 0, 1.5f, 6.0f, 0, 0},
     {"Is that a tornado?!", "Get inside! Get inside now!", "It's coming this way!", "Oh my God, look at it!"}},
    {"a lightning strike", 7, 250.0f, 8.0f, {0, 0.4f, 0.6f, 0.3f, 1.2f, 0, 2.5f, 3.0f, 0, 0},
     {"Jesus! That was close!", "Did you see where it hit?", "Get inside, get inside!", "My ears are ringing..."}},
    {"hail", 6, 120.0f, 6.0f, {0, 0.2f, 0.3f, 0.8f, 1.0f, 0, 1.0f, 6.0f, 0, 0},
     {"Ow! Ow! Get under something!", "My car! My car!", "Those are golf balls!", "Get inside!"}},
    {"a car like no other", 2, 28.0f, 3.0f, {2, 3, 2.5f, 3.0f, 1.5f, 3.0f, 0, 0, 1.0f, 0}, {nullptr}, true, 3.4f, 18.0f},
    {"a car out of nowhere", 7, 70.0f, 5.0f, {0.2f, 2.0f, 3.0f, 1.0f, 2.0f, 0, 1.5f, 1.2f, 1.5f, 0.06f}, {nullptr}},
    {"a flying car", 8, 80.0f, 3.0f, {0.1f, 0.6f, 2.5f, 5.0f, 1.2f, 1.0f, 0.6f, 0.4f, 2.0f, 0.04f}, {nullptr}, true, 9.0f, 26.0f},
};
// To people who had never seen a machine leave the ground without wings: they run, and some drop.
const ShockInfo kPastFlying{"a flying saucer", 8, 80.0f, 3.0f, {0, 0.4f, 2.6f, 0, 1.2f, 0.5f, 1.6f, 2.4f, 2.6f, 0.22f}, {nullptr}, true, 11.0f, 26.0f};
const ShockInfo kPastArrival{"a car out of thin air", 7, 70.0f, 5.0f, {0.1f, 1.4f, 2.6f, 0, 1.8f, 0, 2.0f, 2.2f, 1.6f, 0.3f}, {nullptr}}; // (a thunderclap and a car out of nowhere at arm's length: now and then the knees go)
constexpr int kSeenEverything = 1970; // (after a moon landing, on television: people stare more than they run)

static_assert(sizeof(kShocks) / sizeof(kShocks[0]) == size_t(Shock::Count));

const char* const kReactionNames[] = {"ignore", "glance", "watch", "film", "comment", "approach", "back away", "flee", "point", "faint"};
static_assert(sizeof(kReactionNames) / sizeof(kReactionNames[0]) == size_t(ShockReaction::Count));

} // namespace

const ShockInfo& shockInfo(Shock s, int year)
{
    const size_t i = std::min(size_t(s), size_t(Shock::Count) - 1);
    if (era::filming(year))
        return kShocks[i];
    if (year < kSeenEverything && s == Shock::FlyingCar)
        return kPastFlying;
    if (year < kSeenEverything && s == Shock::OutOfNowhere)
        return kPastArrival;
    // The same as ever, but whoever would have filmed it stands and watches, or points.
    static const std::array<ShockInfo, size_t(Shock::Count)> before = [] {
        std::array<ShockInfo, size_t(Shock::Count)> all{};
        for (size_t k = 0; k < all.size(); ++k) {
            all[k] = kShocks[k];
            float* w = all[k].weights;
            w[size_t(ShockReaction::Watch)] += 0.65f * w[size_t(ShockReaction::Film)];
            w[size_t(ShockReaction::Point)] += 0.35f * w[size_t(ShockReaction::Film)];
            w[size_t(ShockReaction::Film)] = 0.0f;
        }
        return all;
    }();
    return before[i];
}

const char* shockReactionName(ShockReaction r)
{
    return kReactionNames[std::min(size_t(r), size_t(ShockReaction::Count) - 1)];
}

} // namespace sandbox
