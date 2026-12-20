#include "ShockingEvents.h"

#include <algorithm>

namespace sandbox {

namespace {

// Reactions: Ignore, Glance, Watch, Film, Comment, Approach, BackAway, Flee.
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
    {"a tornado", 9, 900.0f, 20.0f, {0, 0.2f, 0.6f, 1.6f, 0.4f, 0, 1.5f, 6.0f},
     {"Is that a tornado?!", "Get inside! Get inside now!", "It's coming this way!", "Oh my God, look at it!"}},
    {"a lightning strike", 7, 250.0f, 8.0f, {0, 0.4f, 0.6f, 0.3f, 1.2f, 0, 2.5f, 3.0f},
     {"Jesus! That was close!", "Did you see where it hit?", "Get inside, get inside!", "My ears are ringing..."}},
    {"hail", 6, 120.0f, 6.0f, {0, 0.2f, 0.3f, 0.8f, 1.0f, 0, 1.0f, 6.0f},
     {"Ow! Ow! Get under something!", "My car! My car!", "Those are golf balls!", "Get inside!"}},
};
static_assert(sizeof(kShocks) / sizeof(kShocks[0]) == size_t(Shock::Count));

const char* const kReactionNames[] = {"ignore", "glance", "watch", "film", "comment", "approach", "back away", "flee"};
static_assert(sizeof(kReactionNames) / sizeof(kReactionNames[0]) == size_t(ShockReaction::Count));

} // namespace

const ShockInfo& shockInfo(Shock s)
{
    return kShocks[std::min(size_t(s), size_t(Shock::Count) - 1)];
}

const char* shockReactionName(ShockReaction r)
{
    return kReactionNames[std::min(size_t(r), size_t(ShockReaction::Count) - 1)];
}

} // namespace sandbox
