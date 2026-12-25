#pragma once
// The time car's own model (AEON, tools/cars/aeon): the parts that move on
// their own, where they hinge, and how they are drawn. Its body, glass and far
// bodies come through the ordinary car model (CarModels.h); everything else in
// the same pack is here: gullwing doors, steering wheel, wheels on their hover
// arms, the plate, the booster, the fuel hatch and the two reactors.

#include "Cars.h"
#include "timetravel/HoverDrive.h"
#include "timetravel/TimeCircuits.h"
#include "timetravel/TimePanel.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::timetravel {

// The measurements that come with the model (assets/cars/aeon/aeon.json), car frame, metres.
struct TimeCarSpec {
    struct Hinge {
        glm::vec3 pivot{0.0f}, axis{0.0f, 0.0f, 1.0f};
        float degrees = 0.0f;
    };
    struct Display { // one row of the dash's dates
        glm::vec3 centre{0.0f}, right{-1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f};
        float width = 0.0f, height = 0.0f;
    };
    float length = 0, width = 0, height = 0, clearance = 0, frontAxleZ = 0, rearAxleZ = 0;
    float frontTrack = 0, rearTrack = 0, frontRadius = 0, rearRadius = 0, frontTyre = 0, rearTyre = 0;
    Hinge doorLeft, doorRight, hatch, hood, steering;
    Hinge foldFront, foldRear; // the left side's; degrees and slide of the hover fold
    float slideFront = 0, slideRear = 0;
    Hinge plate;
    glm::vec3 boosterStowed{0.0f}, nozzle{0.0f};
    glm::vec3 driverHips{0.0f}, passengerHips{0.0f}, driverEye{0.0f}, fuelPort{0.0f};
    std::array<Display, 3> displays; // destination, present, departed
    TimePanelSpec panel;
    Hinge lever;                     // the priming handle (degrees 0: none)
    std::vector<glm::vec3> stacks;   // where the trash reactor smokes
};
bool readTimeCarSpec(const std::string& path, TimeCarSpec& spec);
const TimeCarSpec& timeCarSpec(); // the one in assets (length 0: it isn't there)

// A part's place in the car frame: x -> rotation * x + offset.
struct PartPose {
    glm::mat3 rotation{1.0f};
    glm::vec3 offset{0.0f};
};
PartPose hinged(const TimeCarSpec::Hinge& hinge, float open); // open 0..1
// The left wheel's hub and all that goes with it, `front` or rear, at a point of the change.
PartPose foldedHub(const TimeCarSpec& spec, bool front, const FoldPose& pose);

class TimeCarParts {
public:
    bool load(); // false: no model in assets (the stand-in is drawn)
    bool ready() const { return m_ready; }

    struct Look {
        const Car* car = nullptr;
        glm::vec3 position{0.0f};
        glm::quat rotation{1, 0, 0, 0};
        glm::vec4 paint{1.0f}; // MeshInstance::params
        std::array<redline::physics::WheelState, 4> wheels{};
        float fold = 0.0f, hatch = 0.0f, hood = 0.0f, distance = 0.0f;
        std::array<float, 2> doors{}; // left, right: 0 shut .. 1 up
        const TimeCircuits* circuits = nullptr;
        float lever = 0.0f; // 0 back .. 1 thrown
    };
    void draw(const Look& look, std::vector<redline::MeshInstance>& out) const;
    TimePanel panel; // the dates, the keypad, the log
    // Does a line through the car (car frame) meet the priming handle?
    bool leverAt(const glm::vec3& from, const glm::vec3& along) const;

private:
    struct Part {
        std::unique_ptr<redline::Mesh> left, right; // right: mirrored (paired parts only)
    };
    std::map<std::string, Part> m_parts;
    TimeCarSpec m_spec;
    bool m_ready = false;
};

} // namespace sandbox::timetravel
