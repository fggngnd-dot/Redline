#pragma once
// How bad a scene is: what a cop or a paramedic rolling up would see.
// The police dispatcher reads this for its "gruesome scene" callouts and
// the ambulance crews for how many patients and how urgent.

#include <glm/vec3.hpp>
#include <string>

namespace sandbox {
class PedestrianSystem;
}

namespace sandbox::damage {

enum class SceneLevel : int {
    Clear = 0,    // nobody hurt
    Minor = 1,    // someone hurt, walking wounded
    Serious = 2,  // someone down and bleeding
    Critical = 3, // life-threatening: heavy bleeding, unconscious, or one dead
    Gruesome = 4, // several dead, or severed limbs, crushed heads, exposed bone
};

struct SceneSeverity {
    SceneLevel level = SceneLevel::Clear;
    int victims = 0;        // anyone hurt
    int down = 0;           // lying on the ground
    int dead = 0;
    int critical = 0;       // alive but likely to die without help
    int dismembered = 0;    // a limb (or more) off
    int headTrauma = 0;     // crushed skulls, head shots
    int exposedBone = 0;
    int gunshot = 0;        // victims with gunshot wounds
    float bloodLitres = 0.0f; // shed on the ground around
    int officersDown = 0;
    // A short line for the radio: "two victims down, one deceased, multiple
    // gunshot wounds, heavy blood loss, a traumatic amputation".
    std::string summary() const;
    const char* levelName() const; // "clear", "minor", "serious", "critical", "gruesome"
};

// Everyone hurt within `radius` metres of `centre`.
SceneSeverity assessScene(const PedestrianSystem& people, const glm::vec3& centre, float radius);

} // namespace sandbox::damage
