#pragma once
// People on the floor, the way a den sits: the house on its heels (seiza), the
// guests cross-legged (agura), with hands that reach for what they are doing.
#include "../People.h"

namespace deck::rooms {

struct Kneeler {
    Person person;           // where they sit: at is the middle of the cushion, on its top
    bool cross = false;      // cross-legged rather than on the heels
    float lean = 0.0f;       // radians toward the mat
    float turn = 0.0f, nod = 0.0f; // of the head
    glm::vec3 hand[2]{};     // left, right: where it goes, in the stage's frame
    float reach[2]{};        // 0: resting on the thigh .. 1: at hand[]
};
// Needs Person::act (the club's gestures). Without it they are drawn sitting low instead.
void drawKneeling(const People& people, const Stage& s, const Kneeler& k, const glm::vec3& eye, float seconds);

} // namespace deck::rooms
