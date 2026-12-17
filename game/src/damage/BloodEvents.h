#pragma once
// Something bloody that just happened, for the gore drawing to show
// (sprays, mist, chunks). The simulation queues these; GoreView takes
// them each frame. Wounds that keep bleeding (drips, spurts, pools) are
// read straight from each person's BodyDamage instead.

#include <cstdint>
#include <glm/vec3.hpp>

namespace sandbox::damage {

struct BloodEvent {
    enum class Kind : uint8_t {
        Entry,   // a hole made: a puff of mist back the way it came
        Exit,    // out the far side: a cone of spray onto whatever's behind
        Cut,     // a blade: a flick of drops along the swing
        Blunt,   // a heavy blow that split the skin
        Sever,   // a limb torn off: a burst, and chunks
        Crush,   // a head caved in: a burst, and chunks
        Blast,   // caught in an explosion
    };
    Kind kind = Kind::Entry;
    glm::vec3 point{0.0f};
    glm::vec3 direction{0.0f, 0.0f, 1.0f}; // which way the blood flies
    float amount = 0.5f;                    // 0..1
    uint32_t person = 0;                    // whose (0 = an animal or nobody in particular)
    int bone = -1;
    bool animal = false;
};

} // namespace sandbox::damage
